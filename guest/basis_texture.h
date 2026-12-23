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
inline long shader_create(const uint8_t *p_p, size_t p_n) {
	return syscall(470, p_p, p_n);
}
inline long storage_buffer_create(size_t p_n, const void *p_p) {
	return syscall(471, p_n, p_p);
}
inline long dispatch(long p_shader, const uint32_t *p_ids, size_t p_n, uint32_t p_x, uint32_t p_y, uint32_t p_z) {
	return syscall(472, p_shader, p_ids, p_n, p_x, p_y, p_z);
}
inline long buffer_get_data(long p_id, void *p_p, size_t p_n) {
	return syscall(473, p_id, p_p, p_n);
}
inline void free_rid(long p_id) {
	syscall(474, p_id);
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
inline void halve(const LocalVector<uint8_t> &p_a, uint32_t p_w, uint32_t p_h, TextureKind p_kind, LocalVector<uint8_t> &p_b, uint32_t p_padded_w, uint32_t p_padded_h) {
	static const Light light;
	p_b.resize(size_t(p_padded_w) * p_padded_h * 4);
	const uint8_t *from = p_a.ptr();
	uint8_t *to = p_b.ptr();
	for (uint32_t y = 0; y < p_padded_h; y++) {
		for (uint32_t x = 0; x < p_padded_w; x++, to += 4) {
			const size_t x0 = MIN(x * 2, p_w - 1), x1 = MIN(x * 2 + 1, p_w - 1), y0 = size_t(MIN(y * 2, p_h - 1)) * p_w, y1 = size_t(MIN(y * 2 + 1, p_h - 1)) * p_w;
			const uint8_t *p[4] = { from + (y0 + x0) * 4, from + (y0 + x1) * 4, from + (y1 + x0) * 4, from + (y1 + x1) * 4 };
			if (p_kind == TEXTURE_COLOR) {
				for (int c = 0; c < 3; c++) {
					float v = light.from[p[0][c]] + light.from[p[1][c]] + light.from[p[2][c]] + light.from[p[3][c]];
					to[c] = light.to[int(v * 1024 + .5f)];
				}
				to[3] = (p[0][3] + p[1][3] + p[2][3] + p[3][3] + 2) >> 2;
			} else if (p_kind == TEXTURE_CUTOUT) { // See-through texels carry no colour of their own.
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
			} else if (p_kind == TEXTURE_NORMAL) { // X in red, Y in alpha. Average the directions, then make them unit length.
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
inline bool clean_hdr(uint16_t *p_p, size_t p_n) {
	for (; p_n; --p_n, ++p_p) {
		if ((*p_p & 0x7fff) > 0x7c00) {
			return false;
		}
		if (*p_p & 0x8000) {
			*p_p = 0;
		} else if (*p_p == 0x7c00) {
			*p_p = 0x7bff;
		}
	}
	return true;
}
// Godot lays out the levels of a compressed image as if its size were a multiple of 4, so its own packer stretches the image
// to one first, taking the pixel at each new center. So does this. The last value is a spare one, because the GPU reads whole words.
inline void stretch_hdr(const uint8_t *p_from, uint32_t p_w, uint32_t p_h, LocalVector<uint16_t> &p_to, uint32_t p_padded_w, uint32_t p_padded_h) {
	p_to.resize(size_t(p_padded_w) * p_padded_h * 3 + 1);
	uint16_t *p = p_to.ptr();
	for (uint32_t y = 0; y < p_padded_h; y++) {
		for (uint32_t x = 0; x < p_padded_w; x++, p += 3) {
			memcpy(p, p_from + (size_t(2 * y + 1) * p_h / (2 * p_padded_h) * p_w + size_t(2 * x + 1) * p_w / (2 * p_padded_w)) * 6, 6);
		}
	}
	*p = 0;
}
inline uint16_t to_half(float p_v) { // To the nearest, so that the small levels do not get darker. v is from 0 to 65504.
	if (p_v < 6.103515625e-5f) {
		return uint16_t(p_v * 16777216.f + .5f);
	}
	uint32_t u;
	memcpy(&u, &p_v, 4);
	return (u - (112u << 23) + 0x1000) >> 13;
}
inline void halve_hdr(const LocalVector<uint16_t> &p_a, uint32_t p_w, uint32_t p_h, LocalVector<uint16_t> &p_b, uint32_t p_padded_w, uint32_t p_padded_h) { // HDR is linear light already.
	static float from[0x7c00];
	if (from[1] == 0) {
		for (uint32_t i = 0; i < 0x7c00; i++) {
			from[i] = i < 1024 ? i / 16777216.f : ldexpf(1024 + (i & 1023), int(i >> 10) - 25);
		}
	}
	p_b.resize(size_t(p_padded_w) * p_padded_h * 3 + 1);
	uint16_t *to = p_b.ptr();
	for (uint32_t y = 0; y < p_padded_h; y++) {
		for (uint32_t x = 0; x < p_padded_w; x++, to += 3) {
			const size_t x0 = MIN(x * 2, p_w - 1), x1 = MIN(x * 2 + 1, p_w - 1), y0 = size_t(MIN(y * 2, p_h - 1)) * p_w, y1 = size_t(MIN(y * 2 + 1, p_h - 1)) * p_w;
			const uint16_t *p[4] = { &p_a[(y0 + x0) * 3], &p_a[(y0 + x1) * 3], &p_a[(y1 + x0) * 3], &p_a[(y1 + x1) * 3] };
			for (int c = 0; c < 3; c++) {
				to[c] = to_half((from[p[0][c]] + from[p[1][c]] + from[p[2][c]] + from[p[3][c]]) * .25f);
			}
		}
	}
}
inline uint16_t crc16(const uint8_t *p_p, size_t p_n, uint16_t p_crc = 0) { // basist::crc16 of Basis Universal, shortened.
	p_crc = ~p_crc;
	for (; p_n; --p_n, ++p_p) {
		const uint16_t q = *p_p ^ (p_crc >> 8);
		uint16_t k = (q >> 4) ^ q;
		p_crc = (((p_crc << 8) ^ k) ^ (k << 5)) ^ (k << 12);
	}
	return ~p_crc;
}
struct Level {
	uint32_t w, h, bw, bh;
	LocalVector<uint8_t> blocks;
};
inline const char *encode_ldr(const PackedByteArray &p_pixels, uint32_t p_w, uint32_t p_h, TextureKind p_kind, LocalVector<Level> &p_levels) {
	static const long shader = rd::shader_create(uastc_spirv, uastc_spirv_end - uastc_spirv);
	if (shader <= 0) {
		return "texture shader";
	}
	LocalVector<uint8_t> image, smaller;
	image.resize(p_pixels.size());
	memcpy(image.ptr(), p_pixels.ptr(), p_pixels.size());
	for (;;) {
		p_levels.push_back({ p_w, p_h, (p_w + 3) / 4, (p_h + 3) / 4, {} });
		Level &l = p_levels[p_levels.size() - 1];
		l.blocks.resize(size_t(l.bw) * l.bh * 16);
		const long from = rd::storage_buffer_create(image.size(), image.ptr()), to = rd::storage_buffer_create(l.blocks.size(), nullptr);
		if (from <= 0 || to <= 0) {
			return "texture memory";
		}
		for (uint32_t row = 0; row < l.bh; row += 128) { // Short dispatches keep the screen responsive.
			const uint32_t parameters[5] = { p_w, p_h, row, p_kind == TEXTURE_NORMAL ? 1u : p_kind == TEXTURE_CUTOUT ? 2u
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
		if (p_w == 1 && p_h == 1) {
			break;
		}
		const uint32_t padded_w = MAX(1u, p_w / 2), padded_h = MAX(1u, p_h / 2);
		halve(image, p_w, p_h, p_kind, smaller, padded_w, padded_h);
		SWAP(image, smaller);
		p_w = padded_w;
		p_h = padded_h;
	}
	return nullptr;
}
inline const char *encode_hdr(const PackedByteArray &p_pixels, uint32_t p_w, uint32_t p_h, LocalVector<Level> &p_levels) {
	LocalVector<uint16_t> image, smaller;
	const uint32_t W4 = (p_w + 3) & ~3u, H4 = (p_h + 3) & ~3u;
	stretch_hdr(p_pixels.ptr(), p_w, p_h, image, W4, H4);
	p_w = W4;
	p_h = H4;
	if (!clean_hdr(image.ptr(), size_t(p_w) * p_h * 3)) {
		return "texture pixels";
	}
	static const long shader = rd::shader_create(uastc_hdr_spirv, uastc_hdr_spirv_end - uastc_hdr_spirv);
	if (shader <= 0) {
		return "texture shader";
	}
	for (;;) {
		p_levels.push_back({ p_w, p_h, (p_w + 3) / 4, (p_h + 3) / 4, {} });
		Level &l = p_levels[p_levels.size() - 1];
		l.blocks.resize(size_t(l.bw) * l.bh * 16);
		// Each strip is an image of its own, so that a large image does not need one large buffer.
		const uint32_t strip = CLAMP(65536 / l.bw & ~7u, 8u, 128u);
		for (uint32_t row = 0; row < l.bh; row += strip) {
			const uint32_t rows = MIN(strip, l.bh - row), parameters[5] = { p_w, MIN(rows * 4, p_h - row * 4), 0, 0, 0 };
			const long from = rd::storage_buffer_create((size_t(p_w) * parameters[1] * 6 + 3) & ~size_t(3), &image[size_t(row) * 4 * p_w * 3]), to = rd::storage_buffer_create(size_t(l.bw) * rows * 16, nullptr), p = rd::storage_buffer_create(sizeof(parameters), parameters);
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
		if (p_w == 1 && p_h == 1) {
			return nullptr;
		}
		const uint32_t padded_w = MAX(1u, p_w / 2), padded_h = MAX(1u, p_h / 2);
		halve_hdr(image, p_w, p_h, smaller, padded_w, padded_h);
		SWAP(image, smaller);
		p_w = padded_w;
		p_h = padded_h;
	}
}
// Puts the levels in one .basis file, after the 24 bytes that Godot reads first.
inline void basis_file(const LocalVector<Level> &p_levels, uint32_t p_w, uint32_t p_h, TextureKind p_kind, PackedByteArray &r_out) {
	const bool alpha = p_kind == TEXTURE_NORMAL || p_kind == TEXTURE_CUTOUT, srgb = p_kind == TEXTURE_COLOR || p_kind == TEXTURE_CUTOUT, hdr = p_kind == TEXTURE_HDR;
	const size_t head = sizeof(basist::basis_file_header), table = sizeof(basist::basis_slice_desc) * p_levels.size(), prefix = 24;
	size_t size = head + table;
	for (const Level &l : p_levels) {
		size += l.blocks.size();
	}
	r_out.resize(prefix + size);
	memset(r_out.ptrw(), 0, r_out.size());
	uint8_t *out = r_out.ptrw(), *file = out + prefix;
	// Mode 2 is Basis Universal. The loader takes the pixel format from the Basis data.
	const uint32_t front[6] = { 2, uint32_t(hdr ? Image::FORMAT_RGBH : Image::FORMAT_RGBA8), p_levels.size(), p_w, p_h, hdr ? 5u /* HDR_RGB */ : p_kind == TEXTURE_NORMAL ? 3u /* RG_AS_RA */
				: alpha																																					  ? 2u /* RGBA */
																																										  : 1u /* RGB */ };
	memcpy(out, front, prefix);
	basist::basis_slice_desc *slice = reinterpret_cast<basist::basis_slice_desc *>(file + head);
	size_t at = head + table;
	for (uint32_t i = 0; i < p_levels.size(); i++, slice++) {
		const Level &l = p_levels[i];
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
	header->m_total_slices = p_levels.size();
	header->m_total_images = 1;
	header->m_tex_format = int(hdr ? basist::basis_tex_format::cUASTC_HDR_4x4 : basist::basis_tex_format::cUASTC4x4);
	header->m_flags = (alpha ? basist::cBASISHeaderFlagHasAlphaSlices : 0) | (srgb ? basist::cBASISHeaderFlagSRGB : 0);
	header->m_tex_type = basist::cBASISTexType2D;
	header->m_slice_desc_file_ofs = head;
	header->m_header_crc16 = crc16(file + offsetof(basist::basis_file_header, m_data_size), head - offsetof(basist::basis_file_header, m_data_size));
}
inline const char *basis_texture(const PackedByteArray &p_pixels, uint32_t p_w, uint32_t p_h, TextureKind p_kind, PackedByteArray &r_out) {
	if (p_kind < TEXTURE_COLOR || p_kind > TEXTURE_HDR) {
		return "texture kind";
	}
	if (!p_w || !p_h || p_w > 16384 || p_h > 16384 || size_t(p_pixels.size()) != size_t(p_w) * p_h * (p_kind == TEXTURE_HDR ? 6 : 4)) {
		return "texture size";
	}
	LocalVector<Level> levels;
	if (const char *error = p_kind == TEXTURE_HDR ? encode_hdr(p_pixels, p_w, p_h, levels) : encode_ldr(p_pixels, p_w, p_h, p_kind, levels)) {
		return error;
	}
	basis_file(levels, p_w, p_h, p_kind, r_out);
	return nullptr;
}
