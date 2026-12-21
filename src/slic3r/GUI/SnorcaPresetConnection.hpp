#pragma once

#include <string>

namespace Slic3r { namespace GUI {

// Called only after a printer choice made by the user has been accepted.
void connect_selected_printer_preset();
void reconcile_selected_printer_preset();
std::string connected_selected_preset_address();

}} // namespace Slic3r::GUI
