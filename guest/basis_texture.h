#pragma once

// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-FileCopyrightText: 2019-2024 Binomial LLC
// SPDX-License-Identifier: MIT AND Apache-2.0
// Turns pixels into the bytes PortableCompressedTexture2D stores. The GPU
// writes the UASTC blocks; the file layout is Basis Universal's own.
#include "thirdparty/basis_universal/transcoder/basisu_file_headers.h"

#include "core/io/image.h"
#include "core/variant/variant.h"

#include <unistd.h>

#include <cmath>

enum TextureKind : int { TEXTURE_COLOR,
	TEXTURE_NORMAL,
	TEXTURE_DATA,
	TEXTURE_CUTOUT,
	TEXTURE_HDR };
extern "C" const uint8_t uastc_spirv[];
extern "C" const uint8_t uastc_spirv_end[];
extern "C" const uint8_t uastc_hdr_spirv[];
extern "C" const uint8_t uastc_hdr_spirv_end[];

namespace rd { // The host's five calls. They follow Godot's RenderingDevice.
inline long shader_create(const uint8_t *p, size_t n) {
	return syscall(470, p, n);
}
inline long storage_buffer_create(size_t n, const void *p) {
	return syscall(471, n, p);
}
inline long dispatch(long shader, const uint32_t *ids, size_t n, uint32_t x, uint32_t y, uint32_t z) {
	return syscall(472, shader, ids, n, x, y, z);
}
inline long buffer_get_data(long id, void *p, size_t n) {
	return syscall(473, id, p, n);
}
inline void free_rid(long id) {
	syscall(474, id);
}
} // namespace rd

struct Light { // Colour averages in linear light, or dark edges creep into the small levels.
	float from[256];
	uint8_t to[4097];
	Light() {
		for (int i = 0; i < 256; i++) {
			const float v = i / 255.f;
			from[i] = v <= .04045f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f);
		}
		for (int i = 0; i <= 4096; i++) {
			const float v = i / 4096.f;
			to[i] = uint8_t(255 * (v <= .0031308f ? v * 12.92f : 1.055f * powf(v, 1 / 2.4f) - .055f) + .5f);
		}
	}
};
inline void halve(const LocalVector<uint8_t> &a, uint32_t w, uint32_t h, TextureKind kind, LocalVector<uint8_t> &b, uint32_t W, uint32_t H) {
	static const Light light;
	b.resize(size_t(W) * H * 4);
	const uint8_t *from = a.ptr();
	uint8_t *to = b.ptr();
	for (uint32_t y = 0; y < H; y++) {
		for (uint32_t x = 0; x < W; x++, to += 4) {
			const size_t x0 = MIN(x * 2, w - 1), x1 = MIN(x * 2 + 1, w - 1), y0 = size_t(MIN(y * 2, h - 1)) * w, y1 = size_t(MIN(y * 2 + 1, h - 1)) * w;
			const uint8_t *p[4] = { from + (y0 + x0) * 4, from + (y0 + x1) * 4, from + (y1 + x0) * 4, from + (y1 + x1) * 4 };
			if (kind == TEXTURE_COLOR) {
				for (int c = 0; c < 3; c++) {
					float v = light.from[p[0][c]] + light.from[p[1][c]] + light.from[p[2][c]] + light.from[p[3][c]];
					to[c] = light.to[int(v * 1024 + .5f)];
				}
				to[3] = (p[0][3] + p[1][3] + p[2][3] + p[3][3] + 2) >> 2;
			} else if (kind == TEXTURE_CUTOUT) { // See-through texels carry no colour of their own.
				float c[3] = {}, a = 0;
				for (const uint8_t *q : p) {
					const float weight = q[3] + .01f;
					a += weight;
					for (int k = 0; k < 3; k++) {
						c[k] += light.from[q[k]] * weight;
					}
				}
				for (int k = 0; k < 3; k++) {
					to[k] = light.to[int(c[k] / a * 4096 + .5f)];
				}
				to[3] = (p[0][3] + p[1][3] + p[2][3] + p[3][3] + 2) >> 2;
			} else if (kind == TEXTURE_NORMAL) { // X in red, Y in alpha. Average the directions, then make them unit length.
				float n[3] = {};
				for (const uint8_t *q : p) {
					const float u = q[0] / 127.5f - 1, v = q[3] / 127.5f - 1;
					n[0] += u;
					n[1] += v;
					n[2] += sqrtf(MAX(0.f, 1 - u * u - v * v));
				}
				const float s = 127.5f / MAX(1e-6f, sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]));
				to[0] = to[1] = to[2] = uint8_t(n[0] * s + 128);
				to[3] = uint8_t(n[1] * s + 128);
			} else {
				for (int c = 0; c < 4; c++) {
					to[c] = (p[0][c] + p[1][c] + p[2][c] + p[3][c] + 2) >> 2;
				}
			}
		}
	}
}
// HDR pixels are three half floats: red, green and blue. The format has no sign and no infinity, so a negative value becomes
// 0 and infinity becomes the largest half float, as in Basis Universal's own encoder. A NaN is refused.
inline bool clean_hdr(uint16_t *p, size_t n) {
	for (; n; --n, ++p) {
		if ((*p & 0x7fff) > 0x7c00) {
			return false;
		}
		if (*p & 0x8000) {
			*p = 0;
		} else if (*p == 0x7c00) {
			*p = 0x7bff;
		}
	}
	return true;
}
// Godot lays out the levels of a compressed image as if its size were a multiple of 4, so its own packer stretches the image
// to one first, taking the pixel at each new center. So does this. The last value is a spare one, because the GPU reads whole words.
inline void stretch_hdr(const uint8_t *from, uint32_t w, uint32_t h, LocalVector<uint16_t> &to, uint32_t W, uint32_t H) {
	to.resize(size_t(W) * H * 3 + 1);
	uint16_t *p = to.ptr();
	for (uint32_t y = 0; y < H; y++) {
		for (uint32_t x = 0; x < W; x++, p += 3) {
			memcpy(p, from + (size_t(2 * y + 1) * h / (2 * H) * w + size_t(2 * x + 1) * w / (2 * W)) * 6, 6);
		}
	}
	*p = 0;
}
inline uint16_t to_half(float v) { // To the nearest, so that the small levels do not get darker. v is from 0 to 65504.
	if (v < 6.103515625e-5f) {
		return uint16_t(v * 16777216.f + .5f);
	}
	uint32_t u;
	memcpy(&u, &v, 4);
	return (u - (112u << 23) + 0x1000) >> 13;
}
inline void halve_hdr(const LocalVector<uint16_t> &a, uint32_t w, uint32_t h, LocalVector<uint16_t> &b, uint32_t W, uint32_t H) { // HDR is linear light already.
	static float from[0x7c00];
	if (from[1] == 0) {
		for (uint32_t i = 0; i < 0x7c00; i++) {
			from[i] = i < 1024 ? i / 16777216.f : ldexpf(1024 + (i & 1023), int(i >> 10) - 25);
		}
	}
	b.resize(size_t(W) * H * 3 + 1);
	uint16_t *to = b.ptr();
	for (uint32_t y = 0; y < H; y++) {
		for (uint32_t x = 0; x < W; x++, to += 3) {
			const size_t x0 = MIN(x * 2, w - 1), x1 = MIN(x * 2 + 1, w - 1), y0 = size_t(MIN(y * 2, h - 1)) * w, y1 = size_t(MIN(y * 2 + 1, h - 1)) * w;
			const uint16_t *p[4] = { &a[(y0 + x0) * 3], &a[(y0 + x1) * 3], &a[(y1 + x0) * 3], &a[(y1 + x1) * 3] };
			for (int c = 0; c < 3; c++) {
				to[c] = to_half((from[p[0][c]] + from[p[1][c]] + from[p[2][c]] + from[p[3][c]]) * .25f);
			}
		}
	}
}
inline uint16_t crc16(const uint8_t *p, size_t n, uint16_t crc = 0) { // basist::crc16 of Basis Universal, shortened.
	crc = ~crc;
	for (; n; --n, ++p) {
		const uint16_t q = *p ^ (crc >> 8);
		uint16_t k = (q >> 4) ^ q;
		crc = (((crc << 8) ^ k) ^ (k << 5)) ^ (k << 12);
	}
	return ~crc;
}
struct Level {
	uint32_t w, h, bw, bh;
	LocalVector<uint8_t> blocks;
};
inline const char *encode_ldr(const PackedByteArray &pixels, uint32_t w, uint32_t h, TextureKind kind, LocalVector<Level> &levels) {
	static const long shader = rd::shader_create(uastc_spirv, uastc_spirv_end - uastc_spirv);
	if (shader <= 0) {
		return "texture shader";
	}
	LocalVector<uint8_t> image, smaller;
	image.resize(pixels.size());
	memcpy(image.ptr(), pixels.ptr(), pixels.size());
	for (;;) {
		levels.push_back({ w, h, (w + 3) / 4, (h + 3) / 4, {} });
		Level &l = levels[levels.size() - 1];
		l.blocks.resize(size_t(l.bw) * l.bh * 16);
		const long from = rd::storage_buffer_create(image.size(), image.ptr()), to = rd::storage_buffer_create(l.blocks.size(), nullptr);
		if (from <= 0 || to <= 0) {
			return "texture memory";
		}
		for (uint32_t row = 0; row < l.bh; row += 128) { // Short dispatches keep the screen responsive.
			const uint32_t parameters[5] = { w, h, row, kind == TEXTURE_NORMAL ? 1u : kind == TEXTURE_CUTOUT ? 2u
																											 : 0u,
				0 };
			const long p = rd::storage_buffer_create(sizeof(parameters), parameters);
			const uint32_t ids[3] = { uint32_t(from), uint32_t(to), uint32_t(p) };
			if (rd::dispatch(shader, ids, 3, (l.bw + 7) / 8, (MIN(128u, l.bh - row) + 7) / 8, 1) != 0) {
				return "texture encoding";
			}
			rd::free_rid(p);
		}
		if (rd::buffer_get_data(to, l.blocks.ptr(), l.blocks.size()) != 0) {
			return "texture reading";
		}
		rd::free_rid(from);
		rd::free_rid(to);
		if (w == 1 && h == 1) {
			break;
		}
		const uint32_t W = MAX(1u, w / 2), H = MAX(1u, h / 2);
		halve(image, w, h, kind, smaller, W, H);
		SWAP(image, smaller);
		w = W;
		h = H;
	}
	return nullptr;
}
inline const char *encode_hdr(const PackedByteArray &pixels, uint32_t w, uint32_t h, LocalVector<Level> &levels) {
	LocalVector<uint16_t> image, smaller;
	const uint32_t W4 = (w + 3) & ~3u, H4 = (h + 3) & ~3u;
	stretch_hdr(pixels.ptr(), w, h, image, W4, H4);
	w = W4;
	h = H4;
	if (!clean_hdr(image.ptr(), size_t(w) * h * 3)) {
		return "texture pixels";
	}
	static const long shader = rd::shader_create(uastc_hdr_spirv, uastc_hdr_spirv_end - uastc_hdr_spirv);
	if (shader <= 0) {
		return "texture shader";
	}
	for (;;) {
		levels.push_back({ w, h, (w + 3) / 4, (h + 3) / 4, {} });
		Level &l = levels[levels.size() - 1];
		l.blocks.resize(size_t(l.bw) * l.bh * 16);
		// Each strip is an image of its own, so that a large image does not need one large buffer.
		const uint32_t strip = CLAMP(65536 / l.bw & ~7u, 8u, 128u);
		for (uint32_t row = 0; row < l.bh; row += strip) {
			const uint32_t rows = MIN(strip, l.bh - row), parameters[5] = { w, MIN(rows * 4, h - row * 4), 0, 0, 0 };
			const long from = rd::storage_buffer_create((size_t(w) * parameters[1] * 6 + 3) & ~size_t(3), &image[size_t(row) * 4 * w * 3]), to = rd::storage_buffer_create(size_t(l.bw) * rows * 16, nullptr), p = rd::storage_buffer_create(sizeof(parameters), parameters);
			if (from <= 0 || to <= 0 || p <= 0) {
				return "texture memory";
			}
			const uint32_t ids[3] = { uint32_t(from), uint32_t(to), uint32_t(p) };
			if (rd::dispatch(shader, ids, 3, (l.bw + 7) / 8, (rows + 7) / 8, 1) != 0) {
				return "texture encoding";
			}
			if (rd::buffer_get_data(to, l.blocks.ptr() + size_t(row) * l.bw * 16, size_t(l.bw) * rows * 16) != 0) {
				return "texture reading";
			}
			for (const uint32_t id : ids) {
				rd::free_rid(id);
			}
		}
		if (w == 1 && h == 1) {
			return nullptr;
		}
		const uint32_t W = MAX(1u, w / 2), H = MAX(1u, h / 2);
		halve_hdr(image, w, h, smaller, W, H);
		SWAP(image, smaller);
		w = W;
		h = H;
	}
}
// Puts the levels in one .basis file, after the 24 bytes that Godot reads first.
inline void basis_file(const LocalVector<Level> &levels, uint32_t w, uint32_t h, TextureKind kind, PackedByteArray &r_out) {
	const bool alpha = kind == TEXTURE_NORMAL || kind == TEXTURE_CUTOUT, srgb = kind == TEXTURE_COLOR || kind == TEXTURE_CUTOUT, hdr = kind == TEXTURE_HDR;
	const size_t head = sizeof(basist::basis_file_header), table = sizeof(basist::basis_slice_desc) * levels.size(), prefix = 24;
	size_t size = head + table;
	for (const Level &l : levels) {
		size += l.blocks.size();
	}
	r_out.resize(prefix + size);
	memset(r_out.ptrw(), 0, r_out.size());
	uint8_t *out = r_out.ptrw(), *file = out + prefix;
	// Mode 2 is Basis Universal. The loader takes the pixel format from the Basis data.
	const uint32_t front[6] = { 2, uint32_t(hdr ? Image::FORMAT_RGBH : Image::FORMAT_RGBA8), levels.size(), w, h, hdr ? 5u /* HDR_RGB */ : kind == TEXTURE_NORMAL ? 3u /* RG_AS_RA */
				: alpha																																			  ? 2u /* RGBA */
																																								  : 1u /* RGB */ };
	memcpy(out, front, prefix);
	basist::basis_slice_desc *slice = reinterpret_cast<basist::basis_slice_desc *>(file + head);
	size_t at = head + table;
	for (uint32_t i = 0; i < levels.size(); i++, slice++) {
		const Level &l = levels[i];
		slice->m_level_index = i;
		slice->m_flags = alpha;
		slice->m_orig_width = l.w;
		slice->m_orig_height = l.h;
		slice->m_num_blocks_x = l.bw;
		slice->m_num_blocks_y = l.bh;
		slice->m_file_ofs = at;
		slice->m_file_size = l.blocks.size();
		slice->m_slice_data_crc16 = crc16(l.blocks.ptr(), l.blocks.size());
		memcpy(file + at, l.blocks.ptr(), l.blocks.size());
		at += l.blocks.size();
	}
	basist::basis_file_header *header = reinterpret_cast<basist::basis_file_header *>(file);
	header->m_sig = basist::basis_file_header::cBASISSigValue;
	header->m_ver = 0x13;
	header->m_header_size = head;
	header->m_data_size = size - head;
	header->m_data_crc16 = crc16(file + head, size - head);
	header->m_total_slices = levels.size();
	header->m_total_images = 1;
	header->m_tex_format = int(hdr ? basist::basis_tex_format::cUASTC_HDR_4x4 : basist::basis_tex_format::cUASTC4x4);
	header->m_flags = (alpha ? basist::cBASISHeaderFlagHasAlphaSlices : 0) | (srgb ? basist::cBASISHeaderFlagSRGB : 0);
	header->m_tex_type = basist::cBASISTexType2D;
	header->m_slice_desc_file_ofs = head;
	header->m_header_crc16 = crc16(file + offsetof(basist::basis_file_header, m_data_size), head - offsetof(basist::basis_file_header, m_data_size));
}
inline const char *basis_texture(const PackedByteArray &pixels, uint32_t w, uint32_t h, TextureKind kind, PackedByteArray &r_out) {
	if (kind < TEXTURE_COLOR || kind > TEXTURE_HDR) {
		return "texture kind";
	}
	if (!w || !h || w > 16384 || h > 16384 || size_t(pixels.size()) != size_t(w) * h * (kind == TEXTURE_HDR ? 6 : 4)) {
		return "texture size";
	}
	LocalVector<Level> levels;
	if (const char *error = kind == TEXTURE_HDR ? encode_hdr(pixels, w, h, levels) : encode_ldr(pixels, w, h, kind, levels)) {
		return error;
	}
	basis_file(levels, w, h, kind, r_out);
	return nullptr;
}
