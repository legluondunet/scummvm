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
#include "common/array.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/file.h"
#include "common/textconsole.h"

#include "director/director.h"
#include "director/lingo/lingo.h"
#include "director/lingo/lingo-object.h"
#include "director/lingo/lingo-utils.h"
#include "director/lingo/xlibs/m/movieidxxobj.h"

/**************************************************
 *
 * USED IN:
 * Jewels of the Oracle - Win
 * Jewels of the Oracle - Mac
 *
 **************************************************/

/*
-- MovieIdx External Factory. 16/03/95 - AAF - New
MovieIdx
I     mNew --Creates a new instance of the XObject
X     mDispose --Disposes of XObject instance
SS    mMovieInfo, movieName --Returns movie information for a given name

-- MovieIdx, Movie Index XObject - aep 95.05.01
I mNew --  read map given file name
X mDispose --  dispose of map
SS mMovieInfo -- return info given name
 */

namespace Director {

// Experimental reader for the Windows French 2.00 MovieIdx data table.
// This reads data only; the original Windows DLL is never executed.
struct MovieIndexEntry {
	Common::String name;
	uint16 container;
	uint32 offset;
	uint32 size;
	uint16 flag1;
	uint16 flag2;
};

static Common::Array<MovieIndexEntry> movieIndex;

static bool parseMovieIndex(const byte *data, uint32 size, Common::Array<MovieIndexEntry> &entries) {
	// Only the tested layout is supported by this preliminary patch.
	const uint32 base = 0x2000, segmentSize = 0x50e0;
	const uint32 table = 0x70, nameStart = 0x344a, nameEnd = 0x4b38;
	const uint32 reloc = base + segmentSize;
	if (size != 37376 || READ_LE_UINT16(data) != 0x5a4d ||
			READ_LE_UINT32(data + 0x3c) != 0x250 ||
			READ_LE_UINT16(data + 0x250) != 0x454e ||
			memcmp(data + base + nameEnd, "%d,%ld,%ld,%d,%d", 16) != 0)
		return false;

	const uint16 count = READ_LE_UINT16(data + reloc);
	if (count != 788 || reloc + 2 + count * 8 > size)
		return false;

	Common::Array<MovieIndexEntry> result;
	bool seen[737] = {};
	bool endSeen = false;
	for (uint i = 0; i < count; ++i) {
		const byte *r = data + reloc + 2 + i * 8;
		const uint16 src = READ_LE_UINT16(r + 2);
		if (r[0] != 3 || r[1] != 0 || READ_LE_UINT16(r + 4) != 2 ||
				src < table + 2 || src > 0x3432 || (src - table - 2) % 18 != 0)
			continue;

		const uint slot = (src - table - 2) / 18;
		const uint16 target = READ_LE_UINT16(r + 6);
		if (slot >= 737 || seen[slot] || target < nameStart || target >= nameEnd)
			return false;
		seen[slot] = true;
		const byte *entry = data + base + src - 2;
		const byte *name = data + base + target;
		const byte *limit = data + base + nameEnd;
		if (*name++ != 'p')
			return false;
		Common::String key;
		while (name < limit && *name) {
			const byte c = *name++;
			if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') || key.size() >= 32)
				return false;
			key += (char)c;
		}
		if (name == limit || key.empty())
			return false;

		MovieIndexEntry e;
		e.name = key;
		e.container = READ_LE_UINT16(entry);
		e.offset = READ_LE_UINT32(entry + 6);
		e.size = READ_LE_UINT32(entry + 10);
		e.flag1 = READ_LE_UINT16(entry + 14);
		e.flag2 = READ_LE_UINT16(entry + 16);
		if (key == "END") {
			if (endSeen || slot != 736 || e.container || e.offset || e.size || e.flag1 || e.flag2)
				return false;
			endSeen = true;
			continue;
		}
		if (slot == 736 || e.container < 1 || e.container > 28 || !e.size ||
				e.size > 0x7fffffffU || e.offset > 0x7fffffffU - e.size || e.flag1 > 1 || e.flag2 > 1)
			return false;
		for (uint j = 0; j < result.size(); ++j)
			if (result[j].name == key)
				return false;
		result.push_back(e);
	}
	if (!endSeen || result.size() != 736)
		return false;
	entries = result;
	return true;
}

static bool loadMovieIndex() {
	Common::File file;
	if (!file.open(Common::Path("cipher/stage/movieidx.dll")) &&
			!file.open(Common::Path("movieidx.dll"))) {
		warning("MovieIdx: original movieidx.dll not found");
		return false;
	}
	if (file.size() != 37376) {
		warning("MovieIdx: unsupported DLL size");
		return false;
	}
	byte data[37376];
	if (file.read(data, sizeof(data)) != sizeof(data) ||
			!parseMovieIndex(data, sizeof(data), movieIndex)) {
		warning("MovieIdx: unsupported DLL table layout");
		return false;
	}
	debug(1, "MovieIdx: loaded %u entries", (unsigned)movieIndex.size());
	return true;
}

const char *const MovieIdxXObj::xlibName = "MovieIdx";
const XlibFileDesc MovieIdxXObj::fileNames[] = {
	{ "MovieIdx",		nullptr }, // Jewels of the Oracle - Win
	{ "MovieIdx.XObj",	nullptr }, // Jewels of the Oracle - Mac
	{ nullptr,			nullptr },
};

static const MethodProto xlibMethods[] = {
	{ "new",				MovieIdxXObj::m_new,		 0, 0,	400 },
	{ "dispose",				MovieIdxXObj::m_dispose,		 0, 0,	400 },
	{ "movieInfo",				MovieIdxXObj::m_movieInfo,		 1, 1,	400 },
	{ nullptr, nullptr, 0, 0, 0 }
};

MovieIdxXObject::MovieIdxXObject(ObjectType ObjectType) :Object<MovieIdxXObject>("MovieIdx") {
	_objType = ObjectType;
}

void MovieIdxXObj::open(ObjectType type, const Common::Path &path) {
	if (type == kXObj) {
		MovieIdxXObject::initMethods(xlibMethods);
		MovieIdxXObject *xobj = new MovieIdxXObject(kXObj);
		g_lingo->exposeXObject(xlibName, xobj);
	}
}

void MovieIdxXObj::close(ObjectType type) {
	if (type == kXObj) {
		movieIndex.clear();
		MovieIdxXObject::cleanupMethods();
		g_lingo->_globalvars[xlibName] = Datum();
	}
}

void MovieIdxXObj::m_new(int nargs) {
	if (movieIndex.empty())
		loadMovieIndex();
	g_lingo->dropStack(nargs);
	g_lingo->push(g_lingo->_state->me);
}

void MovieIdxXObj::m_dispose(int nargs) {
	g_lingo->dropStack(nargs);
}

void MovieIdxXObj::m_movieInfo(int nargs) {
	const Common::String name = g_lingo->pop().asString();
	for (uint i = 0; i < movieIndex.size(); ++i) {
		const MovieIndexEntry &e = movieIndex[i];
		if (e.name != name)
			continue;
		const Common::String info = Common::String::format("%u,%u,%u,%u,%u",
				(unsigned)e.container, (unsigned)e.offset, (unsigned)e.size,
				(unsigned)e.flag1, (unsigned)e.flag2);
		debug(1, "MovieIdx: %s -> %s", name.c_str(), info.c_str());
		g_lingo->push(Datum(info));
		return;
	}
	warning("MovieIdx: no entry for '%s'", name.c_str());
	g_lingo->push(Datum(""));
}

}
