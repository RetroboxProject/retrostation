#pragma once
#ifndef ES_APP_LIBRARY_LOADER_H
#define ES_APP_LIBRARY_LOADER_H

class Window;

// Where the library is not read at the start (the frontend starts in Home: see ViewController::setLibraryDeferred), its games are
// read behind it, as soon as they can be, with a notification that tells the system it is at. Whoever asks for the library before
// it ends does not wait for this: it is cancelled and the games are read with the picture of loading in front.
namespace LibraryLoader
{
	bool available(); // is there a processor for it?
	void update(Window* window); // every frame
	void cancel(Window* window); // (if the library is still to be read, it begins again by itself)
}

#endif // ES_APP_LIBRARY_LOADER_H
