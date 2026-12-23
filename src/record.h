// Recording a part of the screen: its picture, what the PC plays and the microphone, each in a file of its own until it's trimmed.
#pragma once
#include "clip.h"
#include "grab.h"
#include <mutex>
#include <thread>

namespace nabbshot
{
struct Recording { bool pc = true, mic = false, clicks = true, keys = true, zoom = false; int fps = 60; }; // what's switched on
struct Taken { fs::path video, pc, mic; int w = 0, h = 0; double length = 0; Image look; std::wstring problem; explicit operator bool () const { return length > 0; } };
class Recorder
{
public:
	Recorder (Box area, Recording, fs::path folder); // area: Windows' own coordinates, on one screen
	~Recorder ();
	void pause (bool); bool paused () const { return held; } double seconds () const; // recorded so far
	void place (int x, int y) { px = x; py = y; } // the window moved
	float loud (bool mic) { return (mic ? micLoud : pcLoud).exchange (0); } // the loudest it's been since last asked
	bool over () const { return ended; } // it stopped by itself: something went wrong, or the disk is nearly full
	Taken stop ();
	static Box fitting (Box area, Box screen); // big enough for a video, and its sides even
private:
	Box area; Recording set; fs::path folder; std::atomic<int> px, py; std::atomic<bool> held {false}, quit {false}, ended {false}; std::atomic<float> pcLoud {0}, micLoud {0};
	mutable std::mutex lock; int64_t began = 0, heldAt = 0, away = 0; Taken got; std::thread film, ears[2]; void run (); void listen (bool mic);
};
// The parts that can be tried without a screen
struct Zooming { double z = 1, x = 0, y = 0; double until = -1; void click (double t, double cx, double cy); bool step (double t, double dt, double mx, double my, int w, int h); }; // step: true while it's moving. x, y: the middle of what's shown
std::wstring keysDown (const std::function<bool (int)>& down, int fresh); // "Ctrl + K" for a shortcut that was just pressed, nothing for ordinary typing
} // namespace nabbshot
