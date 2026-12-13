#include "lantern/Image.h"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace lantern::image {

	namespace {

		// ---- deflate: LZ77 matches over a 32 KiB window, fixed Huffman codes ----

		struct BitWriter
		{
			std::string Out;
			uint32_t Acc = 0;
			int Count = 0;

			void Bits(uint32_t value, int count) // least significant bit first
			{
				Acc |= value << Count;
				Count += count;
				while (Count >= 8)
				{
					Out += (char)(Acc & 0xFF);
					Acc >>= 8;
					Count -= 8;
				}
			}
			void Code(uint32_t code, int length) // a Huffman code: most significant bit first
			{
				uint32_t reversed = 0;
				for (int i = 0; i < length; i++)
					reversed |= ((code >> i) & 1) << (length - 1 - i);
				Bits(reversed, length);
			}
			void Flush()
			{
				if (Count > 0)
					Out += (char)(Acc & 0xFF);
				Acc = 0;
				Count = 0;
			}
		};

		void Literal(BitWriter& w, int v)
		{
			if (v <= 143)
				w.Code(0x30 + v, 8);
			else if (v <= 255)
				w.Code(0x190 + (v - 144), 9);
			else if (v <= 279)
				w.Code(v - 256, 7);
			else
				w.Code(0xC0 + (v - 280), 8);
		}

		constexpr int kLengthBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
		constexpr int kLengthExtra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
		constexpr int kDistBase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
		constexpr int kDistExtra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

		void Match(BitWriter& w, int length, int distance)
		{
			int i = 28;
			while (kLengthBase[i] > length)
				i--;
			Literal(w, 257 + i);
			w.Bits((uint32_t)(length - kLengthBase[i]), kLengthExtra[i]);
			int d = 29;
			while (kDistBase[d] > distance)
				d--;
			w.Code((uint32_t)d, 5);
			w.Bits((uint32_t)(distance - kDistBase[d]), kDistExtra[d]);
		}

		std::string Deflate(const std::string& in)
		{
			constexpr int kWindow = 32768, kHashBits = 15, kMaxChain = 48, kMaxLen = 258;
			BitWriter w;
			w.Bits(1, 1); // the last block
			w.Bits(1, 2); // fixed Huffman codes
			std::vector<int> head((size_t)1 << kHashBits, -1), prev(in.size(), -1);
			const auto* s = reinterpret_cast<const uint8_t*>(in.data());
			const int n = (int)in.size();
			auto hash = [&](int at) {
				return (int)(((s[at] << 10) ^ (s[at + 1] << 5) ^ s[at + 2]) & ((1 << kHashBits) - 1));
			};
			auto insert = [&](int at) {
				if (at + 2 < n)
				{
					const int h = hash(at);
					prev[(size_t)at] = head[(size_t)h];
					head[(size_t)h] = at;
				}
			};
			int i = 0;
			while (i < n)
			{
				int bestLen = 0, bestDist = 0;
				if (i + 2 < n)
				{
					int candidate = head[(size_t)hash(i)];
					for (int chain = 0; candidate >= 0 && i - candidate <= kWindow && chain < kMaxChain; chain++)
					{
						int len = 0;
						const int limit = std::min(kMaxLen, n - i);
						while (len < limit && s[candidate + len] == s[i + len])
							len++;
						if (len > bestLen)
						{
							bestLen = len;
							bestDist = i - candidate;
							if (len == limit)
								break;
						}
						candidate = prev[(size_t)candidate];
					}
				}
				if (bestLen >= 3)
				{
					Match(w, bestLen, bestDist);
					for (int k = 0; k < bestLen; k++)
						insert(i + k);
					i += bestLen;
				}
				else
				{
					Literal(w, s[i]);
					insert(i);
					i++;
				}
			}
			Literal(w, 256);
			w.Flush();
			return w.Out;
		}

		uint32_t Adler32(const std::string& data)
		{
			uint32_t a = 1, b = 0;
			for (unsigned char c : data)
			{
				a = (a + c) % 65521;
				b = (b + a) % 65521;
			}
			return (b << 16) | a;
		}

		uint32_t Crc32(std::string_view data)
		{
			static const std::array<uint32_t, 256> table = [] {
				std::array<uint32_t, 256> t{};
				for (uint32_t n = 0; n < 256; n++)
				{
					uint32_t c = n;
					for (int k = 0; k < 8; k++)
						c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
					t[n] = c;
				}
				return t;
			}();
			uint32_t c = 0xFFFFFFFFu;
			for (unsigned char ch : data)
				c = table[(c ^ ch) & 0xFF] ^ (c >> 8);
			return c ^ 0xFFFFFFFFu;
		}

		void Be32(std::string& out, uint32_t v)
		{
			for (int i = 3; i >= 0; i--)
				out += (char)((v >> (8 * i)) & 0xFF);
		}

		void Chunk(std::string& out, const char* type, const std::string& data)
		{
			Be32(out, (uint32_t)data.size());
			const std::string body = std::string(type, 4) + data;
			out += body;
			Be32(out, Crc32(body));
		}

		int Paeth(int a, int b, int c)
		{
			const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
			return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
		}

	} // namespace

	std::string WritePng(const Pixels& px)
	{
		// The rows, each with the filter whose bytes sum smallest (as signed).
		const size_t stride = (size_t)px.Width * 4;
		std::string raw;
		raw.reserve((stride + 1) * px.Height);
		std::string row(stride, '\0'), best;
		for (int y = 0; y < px.Height; y++)
		{
			const uint8_t* cur = &px.Rgba[(size_t)y * stride];
			const uint8_t* up = y > 0 ? &px.Rgba[(size_t)(y - 1) * stride] : nullptr;
			long bestSum = -1;
			int bestFilter = 0;
			for (int filter = 0; filter < 5; filter++)
			{
				long sum = 0;
				for (size_t i = 0; i < stride; i++)
				{
					const int a = i >= 4 ? cur[i - 4] : 0, b = up ? up[i] : 0, c = (up && i >= 4) ? up[i - 4] : 0;
					int v = cur[i];
					switch (filter)
					{
					case 1: v -= a; break;
					case 2: v -= b; break;
					case 3: v -= (a + b) / 2; break;
					case 4: v -= Paeth(a, b, c); break;
					default: break;
					}
					row[i] = (char)(uint8_t)v;
					sum += std::abs((int)(int8_t)(uint8_t)v);
				}
				if (bestSum < 0 || sum < bestSum)
				{
					bestSum = sum;
					bestFilter = filter;
					best = row;
				}
			}
			raw += (char)bestFilter;
			raw += best;
		}
		std::string zlib = "\x78\x9C";
		zlib += Deflate(raw);
		Be32(zlib, Adler32(raw));

		std::string out = "\x89PNG\r\n\x1A\n";
		std::string header;
		Be32(header, (uint32_t)px.Width);
		Be32(header, (uint32_t)px.Height);
		header += std::string("\x08\x06\x00\x00\x00", 5); // 8-bit RGBA, deflate, adaptive filters, no interlace
		Chunk(out, "IHDR", header);
		Chunk(out, "IDAT", zlib);
		Chunk(out, "IEND", "");
		return out;
	}

} // namespace lantern::image
