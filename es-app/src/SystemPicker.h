#pragma once
#ifndef ES_APP_SYSTEM_PICKER_H
#define ES_APP_SYSTEM_PICKER_H

#include <functional>
#include <string>

class Window;

// Asks for a folder or for a picture, whatever it is for: with the picker of the system on Android, with the file browser of the
// frontend on the rest
namespace SystemPicker
{
	// "selected" is the one there is now, if any; nothing is called if it is cancelled
	void folder(Window* window, const std::string& title, const std::string& selected, const std::function<void(const std::string&)>& onFolder);

	// (on Android the path is the one of a copy, that is there until the next one is asked for)
	void image(Window* window, const std::string& title, const std::string& selected, const std::function<void(const std::string&)>& onImage);

	// Every frame: takes the answer of the picker of Android
	void update();
}

#endif // ES_APP_SYSTEM_PICKER_H
