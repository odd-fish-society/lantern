#include "lantern/Image.h"

// What is done to pixels whatever they were read from: Frame, FitWithin.

#include <algorithm>
#include <cstring>

namespace lantern::image {

	Pixels Frame(const Pixels& in, int frames, int index)
	{
		if (frames <= 1 || in.Width < frames)
			return in;
		const int w = in.Width / frames;
		const int x0 = std::clamp(index, 0, frames - 1) * w;
		Pixels out;
		out.Width = w;
		out.Height = in.Height;
		out.Rgba.resize((size_t)w * in.Height * 4);
		for (int y = 0; y < in.Height; y++)
			std::memcpy(&out.Rgba[(size_t)y * w * 4], &in.Rgba[((size_t)y * in.Width + x0) * 4], (size_t)w * 4);
		return out;
	}

	Pixels FitWithin(const Pixels& in, int maxSide)
	{
		if (maxSide <= 0 || (in.Width <= maxSide && in.Height <= maxSide))
			return in;
		const double scale = (double)maxSide / std::max(in.Width, in.Height);
		Pixels out;
		out.Width = std::max(1, (int)(in.Width * scale + 0.5));
		out.Height = std::max(1, (int)(in.Height * scale + 0.5));
		out.Rgba.resize((size_t)out.Width * out.Height * 4);
		for (int y = 0; y < out.Height; y++)
			for (int x = 0; x < out.Width; x++)
			{
				const int x0 = x * in.Width / out.Width, x1 = std::max(x0 + 1, (x + 1) * in.Width / out.Width);
				const int y0 = y * in.Height / out.Height, y1 = std::max(y0 + 1, (y + 1) * in.Height / out.Height);
				// Colours weighted by alpha, so a clear pixel's colour does not bleed.
				double sum[4] = { 0, 0, 0, 0 };
				for (int sy = y0; sy < y1; sy++)
					for (int sx = x0; sx < x1; sx++)
					{
						const uint8_t* p = &in.Rgba[((size_t)sy * in.Width + sx) * 4];
						for (int k = 0; k < 3; k++)
							sum[k] += p[k] * (double)p[3];
						sum[3] += p[3];
					}
				const double n = (double)(x1 - x0) * (y1 - y0);
				uint8_t* o = &out.Rgba[((size_t)y * out.Width + x) * 4];
				for (int k = 0; k < 3; k++)
					o[k] = (uint8_t)(sum[3] > 0 ? std::min(255.0, sum[k] / sum[3] + 0.5) : 0);
				o[3] = (uint8_t)std::min(255.0, sum[3] / n + 0.5);
			}
		return out;
	}

} // namespace lantern::image
