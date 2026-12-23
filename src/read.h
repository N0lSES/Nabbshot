// Reading what's in a picture: its words (Windows does that, on this computer) and QR codes.
#pragma once
#include "image.h"
#include <functional>

namespace nabbshot
{
struct Word { std::wstring text; Box box; int line = 0; };
struct Code { std::wstring text, kind; Box box; };
struct Reading { std::vector<Word> words; std::vector<Code> codes; bool able = true; }; // able: Windows can read words in some language

Reading readPicture (const Image&, bool words, bool codes); // takes a moment: not on the window's thread
void arrange (std::vector<Word>&); // into rows, top to bottom and left to right
std::wstring textOf (const std::vector<Word>&, size_t from, size_t to, bool oneLine = false); // up to and with to
std::vector<Box> privateParts (const std::vector<Word>&); // where e-mail addresses, phone and card numbers are
std::vector<Box> hiding (const std::vector<Word>&); // the same, with words side by side as one
struct Block { std::wstring text; Box box; int lines = 1; };
std::vector<Block> blocksOf (const std::vector<Word>&, size_t from, size_t to); // sentences that run over several rows as one, for translating
std::wstring wrapped (const std::wstring&, float width, const std::function<float (const std::wstring&)>& measure); // with a new line wherever it's too wide
bool isLink (const std::wstring&); // http or https, nothing else

class Reader // one at a time, somewhere else
{
public:
	static Reader& get ();
	struct Job { Picture image; Box part; bool words = true, codes = false; std::function<void (Reading)> done; std::function<Picture ()> load; }; // load: gets the picture when its turn comes // done: on the reader's own thread
	void ask (Job, bool now = true); // now: before those that can wait
	static void stop (); // finishes what it's on, and no more
private:
	Reader (); struct Inside; Inside* in;
};
} // namespace nabbshot
