// Video files: writing them, reading them back, and making the finished clip out of a recording (Windows does the encoding).
#pragma once
#include "base.h"
#include "backdrop.h"
#include <atomic>

namespace nabbshot
{
struct Film; // a video file being written
struct FilmGone { void operator() (Film*) const; };
using FilmPtr = std::unique_ptr<Film, FilmGone>;
FilmPtr newFilm (const fs::path&, int w, int h, int fps, int bitrate, int sounds); // null if Windows can't. Sizes are even
bool addFrame (Film&, const std::vector<uint8_t>& nv12, int64_t at, int64_t lasts); // in 100 nanosecond steps
bool addSound (Film&, int track, const int16_t*, size_t frames); // 48000 a second, two channels, one after the other
bool finish (Film&);

void toNv12 (const uint32_t* px, size_t stride, int w, int h, std::vector<uint8_t>& out); // stride: pixels from one row to the next
Image fromNv12 (const uint8_t* y, const uint8_t* uv, size_t stride, int w, int h);

struct ClipInfo { int w = 0, h = 0, fps = 30, sounds = 0; double length = 0; explicit operator bool () const { return w > 0 && length > 0; } };
ClipInfo clipInfo (const fs::path&);
Image frameAt (const fs::path&, double seconds);
std::vector<int16_t> soundOf (const fs::path&, int track = 0); // of a video, or a .wav
class Wave // a .wav being written
{
public:
	bool open (const fs::path&); void add (const int16_t*, size_t frames); void close (); ~Wave () { close (); } int64_t frames = 0;
private:
	void* file = nullptr; void head ();
};

struct Make // what a finished clip should be
{
	fs::path from, pc, mic, to; double a = 0, b = 0; // from a to b, in seconds. No pc: the video's own sound
	bool gif = false, apart = false; double most = 0; // most: megabytes, 0 for any size. apart: PC sound and mic each on a track
	float pcLoud = 1, micLoud = 1; bool set = false; Backdrop drop; Beside beside;
};
struct Plan { int w, h, fps, bitrate; };
Plan planFor (const ClipInfo&, double seconds, double megabytes, int sounds, double now); // now: its bits a second as it is
bool make (const Make&, std::atomic<float>& part, std::atomic<bool>& stop, std::wstring& problem);

class Gif
{
public:
	Gif (int w, int h, const std::vector<Image>& like); // like: a few frames to take its colours from
	void add (const Image&, int hundredths); std::vector<uint8_t> done ();
private:
	int w, h; std::vector<uint8_t> out, look, before; std::vector<uint32_t> colours; int wait = 0; size_t last = 0; bool first = true; void stay (); void frame (const std::vector<uint8_t>&, int hundredths);
};
} // namespace nabbshot
