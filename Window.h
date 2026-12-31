#pragma once

#include <string>

class InputLine;
class Session;

// Shows the calculator in a window with keys to click, or with the guide in their place,
// and returns when it is closed. The message is shown until something else is. Throws
// std::runtime_error if this version of Windows cannot show the window.
void showWindow(Session& session, InputLine& input, bool startsWithGuide, const std::string& message = {});

// Starts CCalc once more, only to show the window, without waiting for it. Throws
// std::runtime_error if that is not possible.
void startWindowAlone(bool startsWithGuide);
