#include <string>
namespace Slic3r::GUI { void show_confirmed_multiace_print(const std::string& host); }
#include "PrintHost.hpp"

#include <vector>
#include <thread>
#include <atomic>
#include <exception>
#include <boost/optional.hpp>
#include <boost/log/trivial.hpp>
#include <boost/filesystem.hpp>

#include <wx/string.h>
#include <wx/app.h>
#include <wx/arrstr.h>

#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/Channel.hpp"
#include "MoonRaker.hpp"
#include "OctoPrint.hpp"
#include "Duet.hpp"
#include "FlashAir.hpp"
#include "AstroBox.hpp"
#include "Repetier.hpp"
#include "MKS.hpp"
#include "ESP3D.hpp"
#include "CrealityPrint.hpp"
#include "../GUI/PrintHostDialogs.hpp"
#include "../GUI/MainFrame.hpp"
#include "Obico.hpp"
#include "Flashforge.hpp"
#include "SimplyPrint.hpp"
#include "ElegooLink.hpp"
#include "MultiACE.hpp"   // FOS
#include "../GUI/GUI.hpp"              // SNORCA: show_info
#include "../GUI/GUI_App.hpp"          // SNORCA
#include "libslic3r/PresetBundle.hpp"  // SNORCA
#include "../GUI/format.hpp"           // SNORCA
#include "../GUI/Plater.hpp"            // SNORCA: snorca_open_multiace_page

namespace fs = boost::filesystem;
using boost::optional;
using Slic3r::GUI::PrintHostQueueDialog;

namespace Slic3r {


PrintHost::~PrintHost() {}

PrintHost* PrintHost::get_print_host(DynamicPrintConfig *config, bool change_engine)
{
    PrinterTechnology tech = ptFFF;

    {
        const auto opt = config->option<ConfigOptionEnum<PrinterTechnology>>("printer_technology");
        if (opt != nullptr) {
            tech = opt->value;
        }
    }

    if (tech == ptFFF) {
        const auto opt = config->option<ConfigOptionEnum<PrintHostType>>("host_type");
        const auto host_type = opt != nullptr ? opt->value : htMoonRaker_mqtt;

        switch (host_type) {
            case htMoonRaker_mqtt: return new Moonraker_Mqtt(config, change_engine);
            case htMoonRaker: return new Moonraker(config);
            case htOctoPrint: return new OctoPrint(config);
            case htDuet:      return new Duet(config);
            case htFlashAir:  return new FlashAir(config);
            case htAstroBox:  return new AstroBox(config);
            case htRepetier:  return new Repetier(config);
            case htPrusaLink: return new PrusaLink(config);
            case htPrusaConnect: return new PrusaConnect(config);
            case htMKS:       return new MKS(config);
            case htESP3D:       return new ESP3D(config);
            case htCrealityPrint:    return new CrealityPrint(config);
            case htObico:     return new Obico(config);
            case htFlashforge: return new Flashforge(config);
            case htSimplyPrint: return new SimplyPrint(config);
            case htElegooLink: return new ElegooLink(config);
            case htMultiACE:  return new MultiACE(config);   // FOS
            default:          return nullptr;
        }
    } else {
        return new SL1Host(config);
    }
}

wxString PrintHost::format_error(const std::string &body, const std::string &error, unsigned status) const
{
    if (status != 0) {
        auto wxbody = wxString::FromUTF8(body.data());
        return wxString::Format("HTTP %u: %s", status, wxbody);
    } else {
        if (error.find("curl:Timeout was reached") != std::string::npos) {
            return _L("Connection timed out. Please check if the printer and computer network are functioning properly, and confirm that they are on the same network.");
        }else if(error.find("curl:Couldn't resolve host name")!= std::string::npos){
            return _L("The Hostname/IP/URL could not be parsed, please check it and try again.");
        } else if (error.find("Connection was reset") != std::string::npos){
            return _L("File/data transfer interrupted. Please check the printer and network, then try it again.");
        }
        else {
            return wxString::FromUTF8(error.data());
        }
    }
}


struct PrintHostJobQueue::priv
{
    // XXX: comment on how bg thread works

    PrintHostJobQueue *q;

    Channel<PrintHostJob> channel_jobs;
    Channel<size_t> channel_cancels;
    size_t job_id = 0;
    int prev_progress = -1;
    fs::path source_to_remove;

    std::thread bg_thread;
    std::atomic<bool> bg_exit{false};

    PrintHostQueueDialog *queue_dialog;

    priv(PrintHostJobQueue *q) : q(q) {}

    void emit_progress(int progress);
    void emit_error(wxString error);
    void emit_cancel(size_t id);
    void emit_info(wxString tag, wxString status);
    void start_bg_thread();
    void stop_bg_thread();
    void bg_thread_main();
    void progress_fn(Http::Progress progress, bool &cancel, bool awaiting_handoff);
    void error_fn(wxString error);
    void info_fn(wxString tag, wxString status);
    void remove_source(const fs::path &path);
    void remove_source();
    void perform_job(PrintHostJob the_job);
};

PrintHostJobQueue::PrintHostJobQueue(PrintHostQueueDialog *queue_dialog)
    : p(new priv(this))
{
    p->queue_dialog = queue_dialog;
}

PrintHostJobQueue::~PrintHostJobQueue()
{
    if (p) { p->stop_bg_thread(); }
}

void PrintHostJobQueue::priv::emit_progress(int progress)
{
    auto evt = new PrintHostQueueDialog::Event(GUI::EVT_PRINTHOST_PROGRESS, queue_dialog->GetId(), job_id, progress);
    wxQueueEvent(queue_dialog, evt);
}

void PrintHostJobQueue::priv::emit_error(wxString error)
{
    auto evt = new PrintHostQueueDialog::Event(GUI::EVT_PRINTHOST_ERROR, queue_dialog->GetId(), job_id, std::move(error));
    wxQueueEvent(queue_dialog, evt);
}

void PrintHostJobQueue::priv::emit_info(wxString tag, wxString status)
{
    auto evt = new PrintHostQueueDialog::Event(GUI::EVT_PRINTHOST_INFO, queue_dialog->GetId(), job_id, std::move(tag), std::move(status));
    wxQueueEvent(queue_dialog, evt);
}

void PrintHostJobQueue::priv::emit_cancel(size_t id)
{
    auto evt = new PrintHostQueueDialog::Event(GUI::EVT_PRINTHOST_CANCEL, queue_dialog->GetId(), id);
    wxQueueEvent(queue_dialog, evt);
}

void PrintHostJobQueue::priv::start_bg_thread()
{
    if (bg_thread.joinable()) { return; }

    std::shared_ptr<priv> p2 = q->p;
    bg_thread = std::thread([p2]() {
        p2->bg_thread_main();
    });
}

void PrintHostJobQueue::priv::stop_bg_thread()
{
    if (bg_thread.joinable()) {
        bg_exit = true;
        channel_jobs.push(PrintHostJob()); // Push an empty job to wake up bg_thread in case it's sleeping
        bg_thread.detach();                // Let the background thread go, it should exit on its own
    }
}

void PrintHostJobQueue::priv::bg_thread_main()
{
    // bg thread entry point

    try {
        // Pick up jobs from the job channel:
        while (! bg_exit) {
            auto job = channel_jobs.pop();   // Sleeps in a cond var if there are no jobs
            if (job.empty()) {
                // This happens when the thread is being stopped
                break;
            }

            source_to_remove = job.upload_data.source_path;

            BOOST_LOG_TRIVIAL(debug) << boost::format("PrintHostJobQueue/bg_thread: Received job: [%1%]: `%2%` -> `%3%`, cancelled: %4%")
                % job_id
                % job.upload_data.upload_path
                % job.printhost->get_host()
                % job.cancelled;

            if (! job.cancelled) {
                perform_job(std::move(job));
            }

            remove_source();
            job_id++;
        }
    } catch (const std::exception &e) {
        emit_error(e.what());
    }

    // Cleanup leftover files, if any
    remove_source();
    auto jobs = channel_jobs.lock_rw();
    for (const PrintHostJob &job : *jobs) {
        remove_source(job.upload_data.source_path);
    }
}

void PrintHostJobQueue::priv::progress_fn(Http::Progress progress, bool &cancel, bool awaiting_handoff)
{
    if (bg_exit) {
        cancel = true;
        return;
    }
    if (cancel) {
        // Http or an interactive print option reports that this job was cancelled.
        emit_cancel(job_id);
        return;
    }

    if (channel_cancels.size_hint() > 0) {
        // Lock both queues
        auto cancels = channel_cancels.lock_rw();
        auto jobs = channel_jobs.lock_rw();

        for (size_t cancel_id : *cancels) {
            if (cancel_id == job_id) {
                cancel = true;
            } else if (cancel_id > job_id) {
                const size_t idx = cancel_id - job_id - 1;
                if (idx < jobs->size()) {
                    jobs->at(idx).cancelled = true;
                    BOOST_LOG_TRIVIAL(debug) << boost::format("PrintHostJobQueue: Job id %1% cancelled") % cancel_id;
                    emit_cancel(cancel_id);
                }
            }
        }

        cancels->clear();
    }

    if (! cancel) {
        int gui_progress = progress.ultotal > 0 ? 100*progress.ulnow / progress.ultotal : 0;
        // All bytes can reach multiACE before it responds to the print request.
        if (awaiting_handoff) gui_progress = std::min(gui_progress, 99);
        if (gui_progress != prev_progress) {
            emit_progress(gui_progress);
            prev_progress = gui_progress;
        }
    }
}

void PrintHostJobQueue::priv::error_fn(wxString error)
{
    // check if transfer was not canceled before error occured - than do not show the error
    bool do_emit_err = true;
    if (channel_cancels.size_hint() > 0) {
        // Lock both queues
        auto cancels = channel_cancels.lock_rw();
        auto jobs = channel_jobs.lock_rw();

        for (size_t cancel_id : *cancels) {
            if (cancel_id == job_id) {
                do_emit_err = false;
                emit_cancel(job_id);
            }
            else if (cancel_id > job_id) {
                const size_t idx = cancel_id - job_id - 1;
                if (idx < jobs->size()) {
                    jobs->at(idx).cancelled = true;
                    BOOST_LOG_TRIVIAL(debug) << boost::format("PrintHostJobQueue: Job id %1% cancelled") % cancel_id;
                    emit_cancel(cancel_id);
                }
            }
        }
        cancels->clear();
    }
    if (do_emit_err)
        emit_error(std::move(error));
}

void PrintHostJobQueue::priv::info_fn(wxString tag, wxString status)
{
    emit_info(tag, status);
}

void PrintHostJobQueue::priv::remove_source(const fs::path &path)
{
    if (! path.empty()) {
        boost::system::error_code ec;
        fs::remove(path, ec);
        if (ec) {
            BOOST_LOG_TRIVIAL(error) << boost::format("PrintHostJobQueue: Error removing file `%1%`: %2%") % path % ec;
        }
    }
}

void PrintHostJobQueue::priv::remove_source()
{
    remove_source(source_to_remove);
    source_to_remove.clear();
}

void PrintHostJobQueue::priv::perform_job(PrintHostJob the_job)
{
    emit_progress(0);   // Indicate the upload is starting

    auto finished = std::move(the_job.snorca_finish_wait);
    bool success = the_job.printhost->upload(std::move(the_job.upload_data),
        [this, awaiting_handoff = bool(finished)](Http::Progress progress, bool &cancel) {
            this->progress_fn(std::move(progress), cancel, awaiting_handoff);
        },
        [this, finished](wxString error) {
            if (finished) queue_dialog->CallAfter([finished] { finished->finish(); });
            this->error_fn(std::move(error));
        },
        [this, finished](wxString tag, wxString status) {
            if (tag == snorca_print_wait_phase_tag) {
                if (finished) {
                    const auto phase = status == "ace" ? SnorcaPrintWaitPhase::AceConverting :
                                       status == "direct" ? SnorcaPrintWaitPhase::DirectComputing :
                                       SnorcaPrintWaitPhase::Sending;
                    finished->phase.store(phase, std::memory_order_relaxed);
                }
            } else if (tag.StartsWith("snorca-print-stage/")) {
                long percent = -1;
                if (finished && status.ToLong(&percent)) {
                    std::lock_guard<std::mutex> lock(finished->progress_mutex);
                    finished->stage = tag.AfterLast('/');
                    finished->percent = int(percent);
                }
            } else {
                this->info_fn(std::move(tag), std::move(status));
            }
        }
    );

    if (success) {
        emit_progress(100);
        // SNORCA: say what happened. Started: which filament went to which spool. Not started: one window with
        // the reason, what the job needs next to what is loaded, and a button that opens the multiACE page.  SNORCA
        if (const auto *ma = dynamic_cast<const MultiACE*>(the_job.printhost.get())) {                    // SNORCA
            const std::string host = the_job.printhost->get_host();                                         // SNORCA
            const MultiACE::SnorcaOutcome o = ma->snorca_outcome();                                             // SNORCA
            std::shared_ptr<PrintHost> connection(std::move(the_job.printhost));
            GUI::wxGetApp().CallAfter([host, o, connection, finished = std::move(finished)]() {
                if (finished) finished->finish();                                                         // SNORCA
                if (o.started && GUI::wxGetApp().mainframe)
                    GUI::show_confirmed_multiace_print(host);
                if (o.started && GUI::wxGetApp().plater())   // calm "Printing on <printer>" window with colour names  // SNORCA
                    GUI::wxGetApp().plater()->snorca_show_multiace_started(GUI::from_u8(host), o.plan, [connection]() {
                        return static_cast<const MultiACE&>(*connection).cancel_started_print();
                    });    // SNORCA
                else if (o.started)                                                                         // SNORCA
                    GUI::show_info(nullptr, GUI::format_wxstr(_L("Printing on %1% via multiACE: %2%."),      // SNORCA
                        host, o.summary), _L("Printing via multiACE"));                                  // SNORCA
                else if (GUI::wxGetApp().plater())                                                          // SNORCA
                    GUI::wxGetApp().plater()->snorca_show_multiace_problem(host, GUI::from_u8(o.reason),      // SNORCA
                                                                         o.stored, o.needs, o.loaded);      // SNORCA
            });                                                                                             // SNORCA
        }                                                                                                   // SNORCA
        if (the_job.switch_to_device_tab) {
            const auto mainframe = GUI::wxGetApp().mainframe;
            mainframe->request_select_tab(MainFrame::TabPosition::tpMonitor);
        }
    }
    if (finished) queue_dialog->CallAfter([finished] { finished->finish(); });
}

void PrintHostJobQueue::enqueue(PrintHostJob job)
{
    p->start_bg_thread();
    p->queue_dialog->append_job(job);
    p->channel_jobs.push(std::move(job));
}

void PrintHostJobQueue::cancel(size_t id)
{
    p->channel_cancels.push(id);
}

}
