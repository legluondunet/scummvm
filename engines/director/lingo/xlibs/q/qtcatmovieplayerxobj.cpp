/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "common/system.h"
#include "common/debug.h"
#include "common/events.h"
#include "common/file.h"
#include "common/substream.h"
#include "common/textconsole.h"
#include "graphics/cursorman.h"
#include "graphics/surface.h"
#include "graphics/managed_surface.h"
#include "video/qt_decoder.h"

#include "director/director.h"
#include "director/window.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/q/qtcatmovieplayerxobj.h"

/**************************************************
 *
 * USED IN:
 * Jewels of the Oracle - Win
 * Jewels of the Oracle - Mac
 *
 **************************************************/

/*
-- CatPlayr External Factory. 16/03/95 - AAF - Changed to play concatenated movies
CatPlayr
IS         mNew, fileName --Creates a new instance of the XObject
X          mDispose --Disposes of XObject instance
IIIIIIIIIS mPlay, movieOffset, startTime, duration, interruptable, horizontal, vertical, hideCursor, everyFrame, siblingWindowName --Plays QT


-- QTCatMoviePlayer, QuickTime Player XObject - js 95.05.01
IS         mNew, fileName, -- Open movie and place at h,v
X          mDispose -- Dispose of movie and close file
XIIIIIIIIS mPlay, filesOffset, startTime, duration, interruptable, h, v, hideCursor, playEveryFrame, windowName --  Play movie from start to end

 */

namespace Director {

// Experimental CMV playback for Jewels of the Oracle.
static Common::String catMoviePath;

static bool findCatMovieEnd(Common::File &file, uint32 offset, uint32 &end) {
	const int64 size = file.size();
	if (size < 8 || size > 0x7fffffff || offset >= (uint64)size)
		return false;

	uint32 pos = offset;
	bool hasMoov = false, hasMdat = false;
	while (pos <= (uint32)size - 8) {
		if (!file.seek(pos))
			return false;
		const uint32 length = file.readUint32BE();
		const uint32 type = file.readUint32BE();

		// CMV uses a special terminator: its length can include the
		// following movie. Do not interpret it as a normal QT atom.
		if (type == 0x7465726d) { // term
			end = pos;
			return hasMoov && hasMdat;
		}
		if (length < 8 || length > (uint32)size - pos)
			return false;
		if (type == 0x6d6f6f76) // moov
			hasMoov = true;
		if (type == 0x6d646174) // mdat
			hasMdat = true;
		pos += length;
	}
	return false;
}

static Window *findCatMovieWindow(const Common::String &name) {
	if (name.equalsIgnoreCase("Stage"))
		return g_director->getStage();
	for (auto *window : *g_director->getWindowList()) {
		if (window->getName().equalsIgnoreCase(name))
			return window;
	}
	return nullptr;
}

static void playCatMovie(int offset, int startTime, int duration,
		bool interruptable, int x, int y, bool hideCursor,
		bool everyFrame, const Common::String &windowName) {
	// All calls observed in the Windows French edition request the entire movie.
	// Partial playback and the exact original return semantics need further tests.
	if (startTime != 0 || duration != -1) {
		warning("CatPlayr: unsupported partial playback start=%d duration=%d", startTime, duration);
		return;
	}
	Window *window = findCatMovieWindow(windowName);
	if (!window || !window->getMacWindow()->isVisible()) {
		warning("CatPlayr: missing or hidden window '%s', using current window for test", windowName.c_str());
		window = g_director->getCurrentWindow();
	}
	if (!window || !window->getSurface())
		return;
	Graphics::ManagedSurface *surface = window->getSurface();
	if (surface->w == 0 || surface->h == 0)
		return;
	if (x < 0 || y < 0 || x >= surface->w || y >= surface->h) {
		warning("CatPlayr: invalid destination %d,%d for %dx%d", x, y, (int)surface->w, (int)surface->h);
		return;
	}
	if (offset < 0 || catMoviePath.empty()) {
		warning("CatPlayr probe: invalid movie offset or path");
		return;
	}
	Common::File *file = new Common::File();
	if (!file->open(Common::Path(catMoviePath))) {
		warning("CatPlayr probe: cannot open '%s'", catMoviePath.c_str());
		delete file;
		return;
	}
	uint32 end = 0;
	if (!findCatMovieEnd(*file, (uint32)offset, end)) {
		warning("CatPlayr probe: invalid CMV atoms at %d in %s", offset, catMoviePath.c_str());
		delete file;
		return;
	}
	debug(1, "CatPlayr probe: %s offset=%d size=%u", catMoviePath.c_str(),
			offset, (unsigned)(end - offset));

	// The CMV sample tables store absolute positions in the container.
	// The bounded stream owns the file; the decoder owns the stream.
	Video::QuickTimeDecoder decoder;
	decoder.setChunkBeginOffset((uint32)offset);
	Common::SafeSeekableSubReadStream *stream = new Common::SafeSeekableSubReadStream(
			file, offset, end, DisposeAfterUse::YES);
	if (!decoder.loadStream(stream)) {
		warning("CatPlayr probe: QuickTime load failed at %d", offset);
		return;
	}
	debug(1, "CatPlayr probe: loaded %ux%u frames=%u", (unsigned)decoder.getWidth(),
			(unsigned)decoder.getHeight(), (unsigned)decoder.getFrameCount());
	if (decoder.getWidth() == 0 || decoder.getHeight() == 0)
		return;
	// Use the palette currently selected by the Director scripts, just like
	// Director's own DigitalVideoCastMember in 8-bit mode.
	if (surface->format.isCLUT8())
		decoder.setDitheringPalette(g_director->getPalette());

	debug(1, "CatPlayr: playback window=%s pos=%d,%d surface=%dx%d bpp=%d everyFrame=%d",
			window->getName().c_str(), x, y, (int)surface->w, (int)surface->h,
			(int)surface->format.bytesPerPixel, (int)everyFrame);
	bool previousCursor = false;
	if (hideCursor) {
		previousCursor = CursorMan.isVisible();
		CursorMan.showMouse(false);
	}

	uint32 frames = 0;
	bool interrupted = false;
	bool quit = false;
	decoder.start();
	while (!decoder.endOfVideo()) {
		Common::Event event;
		while (g_director->pollEvent(event)) {
			if (event.type == Common::EVENT_QUIT || event.type == Common::EVENT_RETURN_TO_LAUNCHER) {
				g_director->processEventQUIT();
				quit = true;
				break;
			}
			if (interruptable && (event.type == Common::EVENT_KEYDOWN ||
					event.type == Common::EVENT_LBUTTONDOWN || event.type == Common::EVENT_RBUTTONDOWN)) {
				interrupted = true;
				break;
			}
		}
		if (quit || interrupted)
			break;

		if (decoder.needsUpdate()) {
			const Graphics::Surface *frame = decoder.decodeNextFrame();
			if (frame && frame->getPixels()) {
				const byte *palette = frame->format.isCLUT8() ? decoder.getPalette() : nullptr;
				if (frame->format == surface->format) {
					surface->blitFrom(*frame, Common::Point(x, y));
				} else {
					Graphics::Surface *converted = frame->convertTo(surface->format, palette, 256,
							g_director->getPalette(), 256);
					if (converted) {
						surface->blitFrom(*converted, Common::Point(x, y));
						converted->free();
						delete converted;
					}
				}
				window->getMacWindow()->setContentDirty(true);
				g_director->draw();
				++frames;
			}
		}
		g_system->delayMillis(5);
	}
	decoder.stop();
	if (hideCursor)
		CursorMan.showMouse(previousCursor);
	debug(1, "CatPlayr: playback ended frames=%u interrupted=%d quit=%d",
			(unsigned)frames, (int)interrupted, (int)quit);
}

const char *const QTCatMoviePlayerXObj::xlibName = "CatPlayr";
const XlibFileDesc QTCatMoviePlayerXObj::fileNames[] = {
	{ "CATPLAYR",				nullptr }, // Jewels of the Oracle - Win
	{ "QTCatMoviePlayer.XObj",	nullptr }, // Jewels of the Oracle - Mac
	{ nullptr,					nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",				QTCatMoviePlayerXObj::m_new,		 1, 1,	400 },
	{ "dispose",			QTCatMoviePlayerXObj::m_dispose,	 0, 0,	400 },
	{ "play",				QTCatMoviePlayerXObj::m_play,		 9, 9,	400 },
	{ nullptr, nullptr, 0, 0, 0 }
};

QTCatMoviePlayerXObject::QTCatMoviePlayerXObject(ObjectType ObjectType) :Object<QTCatMoviePlayerXObject>("CatPlayr") {
	_objType = ObjectType;
}

void QTCatMoviePlayerXObj::open(ObjectType type, const Common::Path &path) {
	if (type == kXObj) {
		QTCatMoviePlayerXObject::initMethods(xlibMethods);
		QTCatMoviePlayerXObject *xobj = new QTCatMoviePlayerXObject(kXObj);
		g_lingo->exposeXObject(xlibName, xobj);
	}
}

void QTCatMoviePlayerXObj::close(ObjectType type) {
	if (type == kXObj) {
		catMoviePath.clear();
		QTCatMoviePlayerXObject::cleanupMethods();
		g_lingo->_globalvars[xlibName] = Datum();
	}
}

void QTCatMoviePlayerXObj::m_new(int nargs) {
	const Common::String path = g_lingo->pop().asString();
	uint begin = 0;
	for (uint i = 0; i < path.size(); ++i)
		if (path[i] == '\\' || path[i] == '/' || path[i] == ':')
			begin = i + 1;
	Common::String name = path.substr(begin);
	name.toLowercase();
	catMoviePath = Common::String("video/hqvideo/") + name;
	debug(1, "CatPlayr probe: selected %s", catMoviePath.c_str());
	g_lingo->push(g_lingo->_state->me);
}

void QTCatMoviePlayerXObj::m_dispose(int nargs) {
	g_lingo->dropStack(nargs);
	catMoviePath.clear();
}

void QTCatMoviePlayerXObj::m_play(int nargs) {
	if (nargs != 9) {
		g_lingo->dropStack(nargs);
		g_lingo->push(Datum(0));
		return;
	}
	const Common::String windowName = g_lingo->pop().asString();
	const bool everyFrame = g_lingo->pop().asInt() != 0;
	const bool hideCursor = g_lingo->pop().asInt() != 0;
	const int y = g_lingo->pop().asInt();
	const int x = g_lingo->pop().asInt();
	const bool interruptable = g_lingo->pop().asInt() != 0;
	const int duration = g_lingo->pop().asInt();
	const int startTime = g_lingo->pop().asInt();
	const int offset = g_lingo->pop().asInt();
	playCatMovie(offset, startTime, duration, interruptable, x, y,
			hideCursor, everyFrame, windowName);
	g_lingo->push(Datum(0));
}

}
