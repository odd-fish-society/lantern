#pragma once

// Pictures for the site: a DirectDraw Surface (`.dds`, the texture format of
// many games' interface icons) read into pixels, and pixels written as a
// PNG. The reader takes the largest mip level of a 2D texture in the
// formats game interfaces use: BC1 (DXT1), BC2 (DXT3), BC3 (DXT5), BC4 and
// BC5 (ATI1 / ATI2), and uncompressed 8-bit-per-channel pixels of any
// channel order (the masks a header gives, 16 to 32 bits a pixel), also
// through a DX10 header (its DXGI format one of those). The writer is a
// plain PNG: 8-bit RGBA, each row's filter the one that leaves the smallest
// sum, compressed by a small deflate of Lantern's own (no zlib).

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace lantern::image {

	// 8-bit RGBA pixels, row by row from the top.
	struct Pixels
	{
		// The picture's width in pixels.
		int Width = 0;
		// Its height in pixels.
		int Height = 0;
		// Four bytes a pixel (red, green, blue, alpha), rows from the top.
		std::vector<uint8_t> Rgba;
	};

	// The picture in a `.dds` file's bytes; false and the reason when it is
	// not one, or not in a format the reader takes.
	bool ReadDds(std::string_view bytes, Pixels& out, std::string& error);

	// The pixels as a PNG file's bytes.
	std::string WritePng(const Pixels& pixels);

	// One frame of a strip of `frames` frames side by side (an icon in
	// several states: a game artifact's four rarities), `index` from 0.
	Pixels Frame(const Pixels& pixels, int frames, int index);

	// The pixels scaled down (by box filtering) to fit within `maxSide` on
	// both sides; unchanged when they already fit.
	Pixels FitWithin(const Pixels& pixels, int maxSide);

} // namespace lantern::image
