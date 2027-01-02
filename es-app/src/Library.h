#pragma once
#ifndef ES_APP_LIBRARY_H
#define ES_APP_LIBRARY_H

#include <functional>
#include <string>

class Window;

// The games: the systems of SystemData, and whether they are there. What works on them asks here, and nothing else of the
// frontend waits for them.
//
// They are read at the start, or later when the frontend starts in Home (see defer): behind it, as soon as they can be, with a
// notification that tells the system it is at. Whoever needs them before that does not wait for it: they are read with the
// picture of loading in front, and what was asked for goes on after (see whenReady).
namespace Library
{
	bool pending();	  // they are still to be read
	bool available(); // they were read, and there are some

	// There are games to work on; if not, a notification says why
	bool ready(Window* window);

	// Does `then` with the games read (now, if they are). They are made again meanwhile, and the views too: `then` keeps nothing
	// of them. When they cannot be read now a notification says why, and `then` is not called
	void whenReady(Window* window, const std::function<void()>& then);

	// Can they be read behind Home? (there is a processor for it)
	bool canDefer();
	void defer(Window* window); // (the ones that there were go away: no view can have them)
	void update(Window* window); // every frame
	void cancel(Window* window); // (if they are still to be read, it begins again by itself)

	// Reads them now, all of them again
	void read(Window* window, bool showProgress = true);

	// Why there are none
	std::string problem();
}

#endif // ES_APP_LIBRARY_H
