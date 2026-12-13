#include "lantern/Image.h"

#include <algorithm>
#include <cstring>

namespace lantern::image {

	namespace {

		uint32_t U32(std::string_view b, size_t at)
		{
			uint32_t v = 0;
			for (int i = 3; i >= 0; i--)
				v = (v << 8) | (uint8_t)b[at + (size_t)i];
			return v;
		}

		uint16_t U16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

		// A 5:6:5 colour as RGB.
		void Rgb565(uint16_t c, uint8_t out[3])
		{
			const int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
			out[0] = (uint8_t)((r << 3) | (r >> 2));
			out[1] = (uint8_t)((g << 2) | (g >> 4));
			out[2] = (uint8_t)((b << 3) | (b >> 2));
		}

		// A BC1 colour block's 16 pixels (RGBA); `alphaFromColour` for BC1
		// itself (the 3-colour mode's fourth colour is transparent), not for
		// the colour half of BC2 and BC3.
		void ColourBlock(const uint8_t* block, uint8_t out[16][4], bool alphaFromColour)
		{
			const uint16_t c0 = U16(block), c1 = U16(block + 2);
			uint8_t pal[4][4];
			Rgb565(c0, pal[0]);
			Rgb565(c1, pal[1]);
			pal[0][3] = pal[1][3] = 255;
			if (c0 > c1 || !alphaFromColour)
			{
				for (int k = 0; k < 3; k++)
				{
					pal[2][k] = (uint8_t)((2 * pal[0][k] + pal[1][k]) / 3);
					pal[3][k] = (uint8_t)((pal[0][k] + 2 * pal[1][k]) / 3);
				}
				pal[2][3] = pal[3][3] = 255;
			}
			else
			{
				for (int k = 0; k < 3; k++)
				{
					pal[2][k] = (uint8_t)((pal[0][k] + pal[1][k]) / 2);
					pal[3][k] = 0;
				}
				pal[2][3] = 255;
				pal[3][3] = 0;
			}
			const uint32_t bits = (uint32_t)block[4] | ((uint32_t)block[5] << 8) | ((uint32_t)block[6] << 16) | ((uint32_t)block[7] << 24);
			for (int i = 0; i < 16; i++)
				std::memcpy(out[i], pal[(bits >> (2 * i)) & 3], 4);
		}

		// A BC3 / BC4 alpha block (8 bytes) as 16 values.
		void ValueBlock(const uint8_t* block, uint8_t out[16])
		{
			const int a0 = block[0], a1 = block[1];
			int pal[8] = { a0, a1 };
			if (a0 > a1)
				for (int i = 1; i < 7; i++)
					pal[i + 1] = ((7 - i) * a0 + i * a1) / 7;
			else
			{
				for (int i = 1; i < 5; i++)
					pal[i + 1] = ((5 - i) * a0 + i * a1) / 5;
				pal[6] = 0;
				pal[7] = 255;
			}
			uint64_t bits = 0;
			for (int i = 0; i < 6; i++)
				bits |= (uint64_t)block[2 + i] << (8 * i);
			for (int i = 0; i < 16; i++)
				out[i] = (uint8_t)pal[(bits >> (3 * i)) & 7];
		}

		enum class Format { None, Bc1, Bc2, Bc3, Bc4, Bc5, Masked };

		struct Masks
		{
			uint32_t Bits = 0, R = 0, G = 0, B = 0, A = 0;
		};

		// A mask's channel: its shift and its width.
		uint8_t Channel(uint32_t pixel, uint32_t mask, uint8_t missing)
		{
			if (mask == 0)
				return missing;
			int shift = 0;
			while (((mask >> shift) & 1) == 0)
				shift++;
			int width = 0;
			while (shift + width < 32 && ((mask >> (shift + width)) & 1))
				width++;
			const uint32_t v = (pixel & mask) >> shift;
			if (width >= 8)
				return (uint8_t)(v >> (width - 8));
			return (uint8_t)((v * 255 + ((1u << width) - 1) / 2) / ((1u << width) - 1));
		}

	} // namespace

	bool ReadDds(std::string_view b, Pixels& out, std::string& error)
	{
		if (b.size() < 128 || b.substr(0, 4) != "DDS ")
		{
			error = "not a DDS file";
			return false;
		}
		const int height = (int)U32(b, 12), width = (int)U32(b, 16);
		const uint32_t pfFlags = U32(b, 80);
		const std::string_view fourCc = b.substr(84, 4);
		Masks masks{ U32(b, 88), U32(b, 92), U32(b, 96), U32(b, 100), U32(b, 104) };
		size_t data = 128;
		Format format = Format::None;
		if (pfFlags & 0x4)
		{
			if (fourCc == "DXT1")
				format = Format::Bc1;
			else if (fourCc == "DXT2" || fourCc == "DXT3")
				format = Format::Bc2;
			else if (fourCc == "DXT4" || fourCc == "DXT5")
				format = Format::Bc3;
			else if (fourCc == "ATI1" || fourCc == "BC4U")
				format = Format::Bc4;
			else if (fourCc == "ATI2" || fourCc == "BC5U")
				format = Format::Bc5;
			else if (fourCc == "DX10")
			{
				if (b.size() < 148)
				{
					error = "a DX10 header cut short";
					return false;
				}
				data = 148;
				switch (U32(b, 128))
				{
				case 71: case 72: format = Format::Bc1; break;
				case 74: case 75: format = Format::Bc2; break;
				case 77: case 78: format = Format::Bc3; break;
				case 80: format = Format::Bc4; break;
				case 83: format = Format::Bc5; break;
				case 28: case 29: format = Format::Masked; masks = { 32, 0xFF, 0xFF00, 0xFF0000, 0xFF000000 }; break;
				case 87: case 91: format = Format::Masked; masks = { 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000 }; break;
				case 88: case 93: format = Format::Masked; masks = { 32, 0xFF0000, 0xFF00, 0xFF, 0 }; break;
				default:
					error = "DXGI format " + std::to_string(U32(b, 128)) + " is not one the reader takes (BC1-5, RGBA8, BGRA8)";
					return false;
				}
			}
			else
			{
				error = "the compression '" + std::string(fourCc) + "' is not one the reader takes (DXT1-5, ATI1, ATI2)";
				return false;
			}
		}
		else if (pfFlags & (0x40 | 0x20000 | 0x2 | 0x1))
		{
			if (masks.Bits != 16 && masks.Bits != 24 && masks.Bits != 32)
			{
				error = std::to_string(masks.Bits) + " bits a pixel is not a depth the reader takes (16, 24, 32)";
				return false;
			}
			format = Format::Masked;
			if (!(pfFlags & 0x1))
				masks.A = 0; // no alpha: opaque
			if ((pfFlags & 0x20000) && !(pfFlags & 0x40))
				masks.G = masks.B = masks.R; // luminance
		}
		if (format == Format::None || width <= 0 || height <= 0 || width > 16384 || height > 16384)
		{
			error = "an unreadable DDS header";
			return false;
		}
		out.Width = width;
		out.Height = height;
		out.Rgba.assign((size_t)width * height * 4, 255);
		const uint8_t* p = reinterpret_cast<const uint8_t*>(b.data()) + data;
		const size_t left = b.size() - data;
		if (format == Format::Masked)
		{
			const size_t step = masks.Bits / 8;
			if (left < step * width * height)
			{
				error = "the pixels are cut short";
				return false;
			}
			for (size_t i = 0; i < (size_t)width * height; i++)
			{
				uint32_t px = 0;
				for (size_t k = 0; k < step; k++)
					px |= (uint32_t)p[i * step + k] << (8 * k);
				uint8_t* o = &out.Rgba[i * 4];
				o[0] = Channel(px, masks.R, 0);
				o[1] = Channel(px, masks.G, 0);
				o[2] = Channel(px, masks.B, 0);
				o[3] = Channel(px, masks.A, 255);
			}
			return true;
		}
		const size_t blockBytes = (format == Format::Bc1 || format == Format::Bc4) ? 8 : 16;
		const int bw = (width + 3) / 4, bh = (height + 3) / 4;
		if (left < blockBytes * bw * bh)
		{
			error = "the blocks are cut short";
			return false;
		}
		for (int by = 0; by < bh; by++)
			for (int bx = 0; bx < bw; bx++)
			{
				const uint8_t* block = p + blockBytes * ((size_t)by * bw + bx);
				uint8_t px[16][4];
				switch (format)
				{
				case Format::Bc1: ColourBlock(block, px, true); break;
				case Format::Bc2:
					ColourBlock(block + 8, px, false);
					for (int i = 0; i < 16; i++)
					{
						const int nibble = (block[i / 2] >> (4 * (i & 1))) & 15;
						px[i][3] = (uint8_t)(nibble * 17);
					}
					break;
				case Format::Bc3:
				{
					ColourBlock(block + 8, px, false);
					uint8_t a[16];
					ValueBlock(block, a);
					for (int i = 0; i < 16; i++)
						px[i][3] = a[i];
					break;
				}
				case Format::Bc4:
				{
					uint8_t v[16];
					ValueBlock(block, v);
					for (int i = 0; i < 16; i++)
						px[i][0] = px[i][1] = px[i][2] = v[i], px[i][3] = 255;
					break;
				}
				case Format::Bc5:
				{
					uint8_t r[16], g[16];
					ValueBlock(block, r);
					ValueBlock(block + 8, g);
					for (int i = 0; i < 16; i++)
						px[i][0] = r[i], px[i][1] = g[i], px[i][2] = 0, px[i][3] = 255;
					break;
				}
				default: break;
				}
				for (int i = 0; i < 16; i++)
				{
					const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
					if (x < width && y < height)
						std::memcpy(&out.Rgba[((size_t)y * width + x) * 4], px[i], 4);
				}
			}
		return true;
	}

} // namespace lantern::image
