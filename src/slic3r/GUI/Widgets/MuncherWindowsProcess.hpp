#pragma once

#include <wx/filename.h>
#include <wx/process.h>
#include <wx/stream.h>
#include <wx/timer.h>
#include <wx/utils.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Slic3r::GUI {

// wxMSW's redirected pipes must be drained while the process is running.
// A review can include several thumbnails and exceed the OS pipe buffer.
class MuncherWindowsProcess final : public wxProcess {
public:
    using Completion = std::function<void(bool, const std::string &, const std::string &)>;

    static bool Start(const std::vector<std::string> &args, Completion complete)
    {
        const wxString python = wxFileName(wxString::FromUTF8(args.front())).GetPath() + "/runtime/python.exe";
        std::vector<std::wstring> wide{python.ToStdWstring(), L"-I", L"-B", L"-X", L"utf8"};
        for (const auto &arg : args) wide.emplace_back(wxString::FromUTF8(arg).ToStdWstring());
        std::vector<const wchar_t *> argv;
        for (const auto &arg : wide) argv.push_back(arg.c_str());
        argv.push_back(nullptr);
        std::unique_ptr<MuncherWindowsProcess> process(new MuncherWindowsProcess(std::move(complete)));
        if (wxExecute(argv.data(), wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, process.get()) <= 0)
            return false;
        process->CloseOutput();
        process->m_timer.Start(25);
        process.release(); // wxProcess transfers lifetime to OnTerminate.
        return true;
    }

private:
    explicit MuncherWindowsProcess(Completion complete) : m_complete(std::move(complete)), m_timer(this)
    {
        Redirect();
        Bind(wxEVT_TIMER, [this](wxTimerEvent &) { Drain(); });
    }

    void DrainPipe(wxInputStream *pipe, std::string &result, size_t limit)
    {
        char buffer[8192];
        while (pipe && pipe->CanRead()) {
            const size_t count = pipe->Read(buffer, sizeof(buffer)).LastRead();
            if (!count) break;
            if (count > limit - result.size()) m_overflow = true;
            else result.append(buffer, count);
        }
    }

    void Drain()
    {
        DrainPipe(GetInputStream(), m_output, 16 * 1024 * 1024);
        DrainPipe(GetErrorStream(), m_error, 64 * 1024);
    }

    void OnTerminate(int, int status) override
    {
        m_timer.Stop();
        Drain();
        m_complete(status == 0 && !m_overflow, m_output,
                   m_overflow ? "The converter response exceeded the review size limit." : m_error);
        delete this;
    }

    Completion m_complete;
    wxTimer m_timer;
    std::string m_output, m_error;
    bool m_overflow = false;
};

} // namespace Slic3r::GUI
