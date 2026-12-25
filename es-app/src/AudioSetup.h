#pragma once
#ifndef ES_APP_AUDIO_SETUP_H
#define ES_APP_AUDIO_SETUP_H

#include <string>
#include <utility>
#include <vector>

// Where the sound of the system comes out, asked to its sound server with pactl (PulseAudio's, that PipeWire understands too).
// The server remembers what is chosen.
struct AudioSetup
{
	typedef std::vector<std::pair<std::string, std::string>> Choices; // the name for the server, and the one for the person

	Choices outputs; // (none: there is no server, or no pactl)
	std::string output;

	// What the card of the output can be: stereo, surround, HDMI... Another one can bring other outputs
	std::string card;
	Choices profiles;
	std::string profile;

	static AudioSetup read();

	// (what is playing goes to it too)
	static bool setOutput(const std::string& name);
	bool setProfile(const std::string& name) const;
};

#endif // ES_APP_AUDIO_SETUP_H
