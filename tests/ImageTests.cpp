// The pictures: DDS textures read (uncompressed, BC1, BC3), a strip's frame
// cut, a picture fitted, and the PNG writer's file read back by a small
// inflater of the test's own (the writer uses fixed Huffman codes only).

#include "hamr/test.h"
#include "lantern/Image.h"

#include <cstring>
#include <string>
#include <vector>

namespace lantern_image_tests {

	using namespace lantern::image;

	std::string DdsHeader(int w, int h, uint32_t pfFlags, const char* fourCc, uint32_t bits, uint32_t r, uint32_t g, uint32_t b, uint32_t a)
	{
		std::string out = "DDS ";
		out.resize(128, '\0');
		auto put = [&](size_t at, uint32_t v) {
			for (int i = 0; i < 4; i++)
				out[at + i] = (char)((v >> (8 * i)) & 0xFF);
		};
		put(4, 124);
		put(12, (uint32_t)h);
		put(16, (uint32_t)w);
		put(76, 32);
		put(80, pfFlags);
		if (fourCc)
			std::memcpy(&out[84], fourCc, 4);
		put(88, bits);
		put(92, r);
		put(96, g);
		put(100, b);
		put(104, a);
		return out;
	}

	// ---- a fixed-Huffman inflater: enough to read WritePng's IDAT back ----
	struct BitReader
	{
		const std::string& In;
		size_t Pos = 0;
		int Bit = 0;
		uint32_t Bits(int n)
		{
			uint32_t v = 0;
			for (int i = 0; i < n; i++)
			{
				v |= (uint32_t)(((uint8_t)In[Pos] >> Bit) & 1) << i;
				if (++Bit == 8)
				{
					Bit = 0;
					Pos++;
				}
			}
			return v;
		}
		uint32_t Code(int n) // most significant bit first
		{
			uint32_t v = 0;
			for (int i = 0; i < n; i++)
				v = (v << 1) | Bits(1);
			return v;
		}
	};

	std::string Inflate(const std::string& deflated)
	{
		static const int lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
		static const int lextra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
		static const int dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
		static const int dextra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
		BitReader r{ deflated };
		std::string out;
		const uint32_t last = r.Bits(1), type = r.Bits(2);
		if (last != 1 || type != 1)
			return "bad header";
		for (;;)
		{
			// The fixed code: 7 bits first, then 8, then 9.
			uint32_t code = r.Code(7);
			int sym;
			if (code <= 0x17)
				sym = 256 + (int)code;
			else
			{
				code = (code << 1) | r.Bits(1);
				if (code >= 0x30 && code <= 0xBF)
					sym = (int)code - 0x30;
				else if (code >= 0xC0 && code <= 0xC7)
					sym = 280 + (int)code - 0xC0;
				else
				{
					code = (code << 1) | r.Bits(1);
					sym = 144 + (int)code - 0x190;
				}
			}
			if (sym < 256)
				out += (char)sym;
			else if (sym == 256)
				return out;
			else
			{
				const int li = sym - 257;
				const int len = lbase[li] + (int)r.Bits(lextra[li]);
				const int di = (int)r.Code(5);
				const int dist = dbase[di] + (int)r.Bits(dextra[di]);
				for (int k = 0; k < len; k++)
					out += out[out.size() - (size_t)dist];
			}
		}
	}

	// A PNG's pixels, unfiltered.
	Pixels ReadPng(const std::string& png)
	{
		Pixels px;
		auto be32 = [&](size_t at) {
			uint32_t v = 0;
			for (int i = 0; i < 4; i++)
				v = (v << 8) | (uint8_t)png[at + i];
			return v;
		};
		size_t at = 8;
		std::string idat;
		while (at + 8 <= png.size())
		{
			const uint32_t len = be32(at);
			const std::string type = png.substr(at + 4, 4);
			if (type == "IHDR")
			{
				px.Width = (int)be32(at + 8);
				px.Height = (int)be32(at + 12);
			}
			if (type == "IDAT")
				idat += png.substr(at + 8, len);
			at += 12 + len;
		}
		const std::string raw = Inflate(idat.substr(2, idat.size() - 6));
		const size_t stride = (size_t)px.Width * 4;
		px.Rgba.assign(stride * px.Height, 0);
		for (int y = 0; y < px.Height; y++)
		{
			const int filter = (uint8_t)raw[y * (stride + 1)];
			for (size_t i = 0; i < stride; i++)
			{
				const int v = (uint8_t)raw[y * (stride + 1) + 1 + i];
				const int a = i >= 4 ? px.Rgba[y * stride + i - 4] : 0;
				const int b = y > 0 ? px.Rgba[(y - 1) * stride + i] : 0;
				const int c = (y > 0 && i >= 4) ? px.Rgba[(y - 1) * stride + i - 4] : 0;
				int pred = 0;
				if (filter == 1)
					pred = a;
				else if (filter == 2)
					pred = b;
				else if (filter == 3)
					pred = (a + b) / 2;
				else if (filter == 4)
				{
					const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
					pred = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
				}
				px.Rgba[y * stride + i] = (uint8_t)(v + pred);
			}
		}
		return px;
	}

	TEST_CASE("image: an uncompressed BGRA DDS read, written as a PNG and read back the same")
	{
		const int w = 13, h = 7;
		std::string dds = DdsHeader(w, h, 0x41, nullptr, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000);
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
			{
				dds += (char)(x * 10);          // B
				dds += (char)(y * 30);          // G
				dds += (char)((x * y) % 256);   // R
				dds += (char)(x < 3 ? 0 : 255); // A
			}
		Pixels px;
		std::string error;
		REQUIRE(ReadDds(dds, px, error));
		CHECK(px.Width == w);
		CHECK(px.Height == h);
		const uint8_t* p = &px.Rgba[(2 * w + 5) * 4];
		CHECK(p[0] == 10); // R = x*y
		CHECK(p[1] == 60);
		CHECK(p[2] == 50);
		CHECK(p[3] == 255);
		const std::string png = WritePng(px);
		CHECK(png.substr(0, 8) == std::string("\x89PNG\r\n\x1A\n", 8));
		const Pixels back = ReadPng(png);
		CHECK(back.Width == w);
		CHECK(back.Height == h);
		CHECK(back.Rgba == px.Rgba);
	}

	TEST_CASE("image: a repetitive picture compresses, and still reads back")
	{
		Pixels px;
		px.Width = px.Height = 64;
		px.Rgba.assign(64 * 64 * 4, 0);
		for (size_t i = 0; i < px.Rgba.size(); i += 4)
			px.Rgba[i] = 200, px.Rgba[i + 3] = 255;
		const std::string png = WritePng(px);
		CHECK(png.size() < 1000);
		CHECK(ReadPng(png).Rgba == px.Rgba);
	}

	TEST_CASE("image: BC1 and BC3 blocks, a strip's frame, fitting, and what the reader refuses")
	{
		// BC1: colour 0 pure red, colour 1 pure blue, every pixel index 0 except the last (1).
		std::string bc1 = DdsHeader(4, 4, 0x4, "DXT1", 0, 0, 0, 0, 0);
		const unsigned char block1[8] = { 0x00, 0xF8, 0x1F, 0x00, 0, 0, 0, 0x40 };
		bc1.append(reinterpret_cast<const char*>(block1), 8);
		Pixels px;
		std::string error;
		REQUIRE(ReadDds(bc1, px, error));
		CHECK(px.Rgba[0] == 255);
		CHECK(px.Rgba[2] == 0);
		CHECK(px.Rgba[15 * 4 + 2] == 255); // the last pixel blue
		// BC3: alpha 0..255 by index; colour all white.
		std::string bc3 = DdsHeader(4, 4, 0x4, "DXT5", 0, 0, 0, 0, 0);
		const unsigned char block3[16] = { 255, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0 };
		bc3.append(reinterpret_cast<const char*>(block3), 16);
		REQUIRE(ReadDds(bc3, px, error));
		CHECK(px.Rgba[3] == 255);
		CHECK(px.Rgba[0] == 255);

		Pixels strip;
		strip.Width = 8;
		strip.Height = 2;
		strip.Rgba.assign(8 * 2 * 4, 0);
		for (int y = 0; y < 2; y++)
			for (int x = 0; x < 8; x++)
				strip.Rgba[(y * 8 + x) * 4] = (uint8_t)(x / 2); // frame number in red
		const Pixels third = Frame(strip, 4, 2);
		CHECK(third.Width == 2);
		CHECK(third.Rgba[0] == 2);
		CHECK(third.Rgba[(1 * 2 + 1) * 4] == 2);
		const Pixels fitted = FitWithin(strip, 4);
		CHECK(fitted.Width == 4);
		CHECK(fitted.Height == 1);

		CHECK(!ReadDds("not a texture", px, error));
		CHECK(!ReadDds(DdsHeader(4, 4, 0x4, "BC7X", 0, 0, 0, 0, 0), px, error));
		CHECK(error.find("not one the reader takes") != std::string::npos);
		CHECK(!ReadDds(DdsHeader(4, 4, 0x4, "DXT1", 0, 0, 0, 0, 0), px, error)); // no blocks
	}

} // namespace lantern_image_tests
