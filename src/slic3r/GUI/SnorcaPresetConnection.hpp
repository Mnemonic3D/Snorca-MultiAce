#pragma once

namespace Slic3r { namespace GUI {

// Called only after a printer choice made by the user has been accepted.
void connect_selected_printer_preset();
void reconcile_selected_printer_preset();

}} // namespace Slic3r::GUI
