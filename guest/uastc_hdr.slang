// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-FileCopyrightText: 2019-2024 Binomial LLC
// SPDX-License-Identifier: MIT AND Apache-2.0
// UASTC HDR 4x4, which is a part of ASTC HDR: endpoint modes 11 (two colours) and 7 (a colour and its darker self) with
// one partition, or two of those that BC6H has too. Other ASTC blocks do not transcode to BC6H.
[[vk::binding(0, 0)]] StructuredBuffer<uint> src; // red, green and blue as half floats, without gaps
[[vk::binding(1, 0)]] RWStructuredBuffer<uint4> dst;
[[vk::binding(2, 0)]] StructuredBuffer<uint> par; // width, height, first block row, unused, control
#include "hdr_table.slang"
static const float BIAS = 0.125; // Errors are counted in log2(x + BIAS), so that near black they fade out.
static const float BC6H = 0.7; // How much the BC6H form counts. Desktop GPUs show that one.
static const uint TRIES = 4;
static const float TOP = 63472; // The largest endpoint that is not infinite.
static float3 Q[16]; // the texels in ASTC's own logarithmic scale
static float3 L[16]; // the texels as log2(x + BIAS)
static float3 S[16]; // how much an error in Q shows in L, squared

float number(uint h) {
	uint e = h >> 10, m = h & 1023;
	return e == 0 ? m * 5.9604644775390625e-8 : asfloat((e + 112) << 23 | m << 13);
}
float scale(uint h) {
	float m = (h & 1023) * 8, e = (h >> 10) * 2048;
	return e + (m < 1536 ? m / 3 : m < 5632 ? (m + 512) / 4
											: (m + 2048) / 5);
}
uint half_of(int q) {
	int m = q & 2047;
	m = m < 512 ? 3 * m : m >= 1536 ? 5 * m - 2048
									: 4 * m - 512;
	return uint((q >> 11 << 10) + (m >> 3));
}
float seen(int q) {
	return log2(number(half_of(q)) + BIAS);
}

int sign(uint v, uint n) {
	return int(v << (32 - n)) >> (32 - n);
}
uint bit(uint v, uint i) {
	return v >> i & 1;
}
struct Pair {
	int3 e[2];
}; // in 12 bits
int3 major(int3 v, uint c) {
	return c == 1 ? v.yxz : c == 2 ? v.zyx
								   : v;
}
Pair decode11(uint v[6]) {
	Pair o;
	uint c = bit(v[4], 7) | bit(v[5], 7) << 1;
	if (c == 3) {
		o.e[0] = int3(v[0] << 4, v[2] << 4, (v[4] & 127) << 5);
		o.e[1] = int3(v[1] << 4, v[3] << 4, (v[5] & 127) << 5);
		return o;
	}
	uint mode = bit(v[1], 7) | bit(v[2], 7) << 1 | bit(v[3], 7) << 2, m = 1u << mode;
	uint a = v[0] | bit(v[1], 6) << 8, b0 = v[2] & 63, b1 = v[3] & 63, k = v[1] & 63,
		 n = mode == 0 || mode == 2	 ? 7
			: mode == 4 || mode == 6 ? 5
									 : 6;
	uint x0 = bit(v[2], 6), x1 = bit(v[3], 6), x2 = bit(v[4], 6), x3 = bit(v[5], 6), x4 = bit(v[4], 5),
		 x5 = bit(v[5], 5);
	int d0 = sign(v[4], n), d1 = sign(v[5], n);
	if ((m & 0xA4) != 0) {
		a |= x0 << 9;
	}
	if ((m & 0x08) != 0) {
		a |= x2 << 9;
	}
	if ((m & 0x50) != 0) {
		a |= x4 << 9 | x5 << 10;
	}
	if ((m & 0xA0) != 0) {
		a |= x1 << 10;
	}
	if ((m & 0xC0) != 0) {
		a |= x2 << 11;
	}
	if ((m & 0x04) != 0) {
		k |= x1 << 6;
	}
	if ((m & 0xE8) != 0) {
		k |= x3 << 6;
	}
	if ((m & 0x20) != 0) {
		k |= x2 << 7;
	}
	if ((m & 0x5B) != 0) {
		b0 |= x0 << 6;
		b1 |= x1 << 6;
	}
	if ((m & 0x12) != 0) {
		b0 |= x2 << 7;
		b1 |= x3 << 7;
	}
	int A = int(a), s = int(mode >> 1) ^ 3;
	int3 h = int3(A, A - int(b0), A - int(b1)), l = h - int(k) - int3(0, d0, d1);
	o.e[0] = major(clamp(l << s, 0, 4095), c);
	o.e[1] = major(clamp(h << s, 0, 4095), c);
	return o;
}
Pair decode7(uint v[6]) {
	uint mv = v[0] >> 6 | bit(v[1], 7) << 2 | bit(v[2], 7) << 3, c = 0, mode = 5;
	if ((mv & 12) != 12) {
		c = mv >> 2;
		mode = mv & 3;
	} else if (mv != 15) {
		c = mv & 3;
		mode = 4;
	}
	uint r = v[0] & 63, g = v[1] & 31, b = v[2] & 31, s = v[3] & 31, m = 1u << mode;
	uint x0 = bit(v[1], 6), x1 = bit(v[1], 5), x2 = bit(v[2], 6), x3 = bit(v[2], 5), x4 = bit(v[3], 7),
		 x5 = bit(v[3], 6), x6 = bit(v[3], 5);
	if ((m & 0x30) != 0) {
		g |= x0 << 6;
		b |= x2 << 6;
	}
	if ((m & 0x3A) != 0) {
		g |= x1 << 5;
		b |= x3 << 5;
	}
	if ((m & 0x3D) != 0) {
		s |= x6 << 5;
	}
	if ((m & 0x2D) != 0) {
		s |= x5 << 6;
	}
	if ((m & 0x04) != 0) {
		s |= x4 << 7;
		r |= x3 << 6;
	}
	if ((m & 0x3B) != 0) {
		r |= x4 << 6;
	}
	if ((m & 0x10) != 0) {
		r |= x5 << 7;
	}
	if ((m & 0x0F) != 0) {
		r |= x2 << 7;
	}
	if ((m & 0x05) != 0) {
		r |= x1 << 8 | x0 << 9;
	}
	if ((m & 0x0A) != 0) {
		r |= x0 << 8;
	}
	if ((m & 0x02) != 0) {
		r |= x6 << 9 | x5 << 10;
	}
	if ((m & 0x01) != 0) {
		r |= x3 << 10;
	}
	int n = mode == 0 ? 1 : int(mode);
	int3 h = int3(r, g, b) << n;
	if (mode != 5) {
		h.y = h.x - h.y;
		h.z = h.x - h.z;
	}
	h = major(h, c);
	Pair o;
	o.e[1] = clamp(h, 0, 4095);
	o.e[0] = clamp(h - int(s << n), 0, 4095);
	return o;
}
struct Values {
	uint v[6];
};
Values pack11(uint mode, float3 lo, float3 hi) { // mode 8 has no differences
	Values o;
	float3 a = lo, b = hi;
	if (mode == 8) {
		if (dot(a, float3(1)) > dot(b, float3(1))) {
			a = hi;
			b = lo;
		}
		uint3 l = uint3(min(round(a / float3(256, 256, 512)), float3(247, 247, 123))),
			  h = uint3(min(round(b / float3(256, 256, 512)), float3(247, 247, 123)));
		o.v = { l.x, h.x, l.y, h.y, l.z | 128, h.z | 128 };
		return o;
	}
	float3 t = max(a, b);
	uint c = t.x >= t.y && t.x >= t.z ? 0 : t.y >= t.z ? 1
													   : 2;
	if (a[c] > b[c]) {
		float3 s = a;
		a = b;
		b = s;
	}
	uint n = 9 + (mode >> 1);
	float s = 1u << (16 - n);
	int top = int(0xF800u >> (16 - n)) - 1;
	int3 l = min(major(int3(round(a / s)), c), top), h = min(major(int3(round(b / s)), c), top);
	static const uint NB[8] = { 7, 8, 6, 7, 8, 6, 7, 6 }, NC[8] = { 6, 6, 7, 7, 6, 7, 7, 7 },
					  ND[8] = { 7, 6, 7, 6, 5, 6, 5, 6 };
	uint nc = mode == 5 ? 8 : NC[mode];
	int half_d = 1 << (ND[mode] - 1);
	uint A = uint(h.x), b0 = uint(clamp(h.x - h.y, 0, (1 << NB[mode]) - 1)),
		 b1 = uint(clamp(h.x - h.z, 0, (1 << NB[mode]) - 1)), k = uint(clamp(h.x - l.x, 0, (1 << nc) - 1));
	uint d0 = uint(clamp(int(A - b0 - k) - l.y, -half_d, half_d - 1)),
		 d1 = uint(clamp(int(A - b1 - k) - l.z, -half_d, half_d - 1)), x0 = bit(b0, 6), x1 = bit(b1, 6),
		 x2 = bit(d0, 6), x3 = bit(d1, 6), x4 = bit(d0, 5), x5 = bit(d1, 5);
	switch (mode) {
		case 1:
			x2 = bit(b0, 7);
			x3 = bit(b1, 7);
			break;
		case 2:
			x0 = bit(A, 9);
			x1 = bit(k, 6);
			break;
		case 3:
			x2 = bit(A, 9);
			x3 = bit(k, 6);
			break;
		case 4:
			x2 = bit(b0, 7);
			x3 = bit(b1, 7);
			x4 = bit(A, 9);
			x5 = bit(A, 10);
			break;
		case 5:
			x0 = bit(A, 9);
			x1 = bit(A, 10);
			x2 = bit(k, 7);
			x3 = bit(k, 6);
			break;
		case 6:
			x2 = bit(A, 11);
			x3 = bit(k, 6);
			x4 = bit(A, 9);
			x5 = bit(A, 10);
			break;
		case 7:
			x0 = bit(A, 9);
			x1 = bit(A, 10);
			x2 = bit(A, 11);
			x3 = bit(k, 6);
			break;
		default:
			break;
	}
	o.v = { A & 255,
		bit(mode, 0) << 7 | bit(A, 8) << 6 | k & 63,
		bit(mode, 1) << 7 | x0 << 6 | b0 & 63,
		bit(mode, 2) << 7 | x1 << 6 | b1 & 63,
		bit(c, 0) << 7 | x2 << 6 | x4 << 5 | d0 & 31,
		bit(c, 1) << 7 | x3 << 6 | x5 << 5 | d1 & 31 };
	return o;
}
Values pack7(uint mode, float3 hi, float down) {
	static const uint NR[6] = { 11, 11, 10, 9, 8, 7 }, NG[6] = { 5, 6, 5, 6, 7, 7 }, NS[6] = { 7, 5, 8, 7, 6, 7 };
	uint c = mode == 5 || (hi.x >= hi.y && hi.x >= hi.z) ? 0 : hi.y >= hi.z ? 1
																			: 2,
		 n = NR[mode];
	float s = 1u << (16 - n);
	int3 h = min(major(int3(round(hi / s)), c), int(0xF800u >> (16 - n)) - 1);
	uint r = uint(h.x), g = uint(clamp(mode == 5 ? h.y : h.x - h.y, 0, (1 << NG[mode]) - 1)),
		 b = uint(clamp(mode == 5 ? h.z : h.x - h.z, 0, (1 << NG[mode]) - 1)),
		 k = uint(clamp(int(round(down / s)), 0, (1 << NS[mode]) - 1));
	uint mv = mode < 4 ? c << 2 | mode : mode == 4 ? 12 | c
												   : 15,
		 m = 1u << mode, x0, x1, x2, x3, x4, x5, x6;
	x0 = (m & 0x30) != 0 ? bit(g, 6) : (m & 0x0A) != 0 ? bit(r, 8)
													   : bit(r, 9);
	x1 = (m & 0x3A) != 0 ? bit(g, 5) : bit(r, 8);
	x2 = (m & 0x30) != 0 ? bit(b, 6) : bit(r, 7);
	x3 = (m & 0x3A) != 0 ? bit(b, 5) : (m & 0x04) != 0 ? bit(r, 6)
													   : bit(r, 10);
	x4 = (m & 0x04) != 0 ? bit(k, 7) : bit(r, 6);
	x5 = (m & 0x2D) != 0 ? bit(k, 6) : (m & 0x10) != 0 ? bit(r, 7)
													   : bit(r, 10);
	x6 = (m & 0x3D) != 0 ? bit(k, 5) : bit(r, 9);
	Values o;
	o.v = { (mv & 3) << 6 | r & 63,
		bit(mv, 2) << 7 | x0 << 6 | x1 << 5 | g & 31,
		bit(mv, 3) << 7 | x2 << 6 | x3 << 5 | b & 31,
		x4 << 7 | x5 << 6 | x6 << 5 | k & 31,
		0,
		0 };
	return o;
}

struct Way {
	bool two;
	uint weights, near;
}; // two colours or one, the weights' range, the row of NEAREST
struct Fit {
	uint v[2][6];
	uint w[16];
	float err;
}; // the values of each part, the weights' codes
struct Goal {
	float3 lo, hi, trust;
	float down;
};
static const uint COUNT[9] = { 0, 3, 4, 5, 6, 8, 10, 12, 16 };
Pair decode(Way y, uint v[6]) {
	return y.two ? decode11(v) : decode7(v);
}
bool finite(Pair p) {
	return all(p.e[0] < 3968) && all(p.e[1] < 3968);
}
int3 blog(int3 h, uint bits) {
	return (h * 64 + 30) / (31 << (16 - bits));
} // Basis Universal's step from half floats to BC6H's endpoints
int3 unblog(int3 v, uint bits) {
	return bits >= 15
			? v
			: select(v == 0, int3(0), select(v == (1 << bits) - 1, int3(0xffff), ((v << 16) + 0x8000) >> bits));
}
// The precision that BC6H keeps for these endpoints. It stores all but the first as differences.
uint precision(int3 h[4], bool parts) {
	static const uint4 ONE[3] = { { 16, 4, 4, 4 }, { 12, 8, 8, 8 }, { 11, 9, 9, 9 } };
	static const uint4 TWO[9] = { { 11, 5, 4, 4 }, { 11, 4, 5, 4 }, { 11, 4, 4, 5 }, { 10, 5, 5, 5 }, { 9, 5, 5, 5 },
		{ 8, 6, 5, 5 }, { 8, 5, 6, 5 }, { 8, 5, 5, 6 }, { 7, 6, 6, 6 } };
	for (uint i = 0; i < (parts ? 9 : 3); i++) {
		uint4 m = parts ? TWO[i] : ONE[i];
		int3 a = blog(h[0], m.x), b = blog(h[1], m.x), c = a, d = b;
		if (parts) {
			c = blog(h[2], m.x);
			d = blog(h[3], m.x);
		}
		if (all(max(max(a, b), max(c, d)) - min(min(a, b), min(c, d)) < int3(1u << (m.yzw - 1)))) {
			return m.x;
		}
	}
	return parts ? 6 : 10;
}
// The best weights for these values, and the error of both forms the block is shown in: ASTC as it is, and BC6H.
void assign(Way y, uint part, inout Fit f) {
	f.err = 1e30;
	uint parts = part == 0 ? 1 : 2, n = COUNT[y.weights];
	int3 q[4], h[4];
	q[2] = 0;
	q[3] = 0;
	h[2] = 0;
	h[3] = 0;
	for (uint s = 0; s < parts; s++) {
		Pair p = decode(y, f.v[s]);
		if (!finite(p)) {
			return;
		}
		for (uint k = 0; k < 2; k++) {
			q[s * 2 + k] = p.e[k] * 16;
			for (uint c = 0; c < 3; c++) {
				h[s * 2 + k][c] = int(half_of(q[s * 2 + k][c]));
			}
		}
	}
	uint bits = precision(h, parts == 2);
	float3 astc[2][16], bc6h[2][16];
	for (uint s = 0; s < parts; s++) {
		int3 a = unblog(blog(h[s * 2], bits), bits), b = unblog(blog(h[s * 2 + 1], bits), bits);
		for (uint i = 0; i < n; i++) {
			int w = int(WEIGHTS[y.weights * 16 - 16 + i]), u = int(BC6H_WEIGHTS[y.weights * 16 - 16 + i]);
			int3 x = (q[s * 2] * (64 - w) + q[s * 2 + 1] * w + 32) >> 6,
				 z = (((a * (64 - u) + b * u + 32) >> 6) * 31) >> 6;
			astc[s][i] = float3(seen(x.x), seen(x.y), seen(x.z));
			bc6h[s][i] = log2(float3(number(z.x), number(z.y), number(z.z)) + BIAS);
		}
	}
	float sum = 0;
	for (uint t = 0; t < 16; t++) {
		uint s = bit(part, t);
		float best = 1e30;
		for (uint i = 0; i < n; i++) {
			float3 d = astc[s][i] - L[t], g = bc6h[s][i] - L[t];
			float e = dot(d, d) * (1 - BC6H) + dot(g, g) * BC6H;
			if (e < best) {
				best = e;
				f.w[t] = i;
			}
		}
		sum += best;
	}
	f.err = sum;
}
// The endpoints that suit the weights t best.
Goal aim(Way y, uint mask, float t[16]) {
	float3 aa = 0, ab = 0, bb = 0, pa = 0, pb = 0;
	Goal g;
	for (uint i = 0; i < 16; i++) {
		if (bit(mask, i) != 0) {
			float w = t[i], v = 1 - w;
			aa += S[i] * v * v;
			ab += S[i] * v * w;
			bb += S[i] * w * w;
			pa += S[i] * v * Q[i];
			pb += S[i] * w * Q[i];
		}
	}
	g.trust = aa + 2 * ab + bb;
	g.down = 0;
	if (y.two) {
		float3 det = aa * bb - ab * ab, mean = (pa + pb) / g.trust;
		for (uint c = 0; c < 3; c++) {
			bool flat = det[c] < 1e-6 * g.trust[c] * g.trust[c];
			g.lo[c] = flat ? mean[c] : (pa[c] * bb[c] - pb[c] * ab[c]) / det[c];
			g.hi[c] = flat ? mean[c] : (pb[c] * aa[c] - pa[c] * ab[c]) / det[c];
		}
	} else {
		float3 d = (aa + ab) / g.trust, q = (pa + pb) / g.trust; // the means of 1 - t and of the texels
		g.down = max(0, -dot(pa - d * (pa + pb), float3(1)) / max(1e-9, dot(aa - d * d * g.trust, float3(1))));
		g.hi = q + g.down * d;
		g.lo = g.hi - g.down;
	}
	g.lo = clamp(g.lo, 0, TOP);
	g.hi = clamp(g.hi, 0, TOP);
	return g;
}
float distance(Pair p, Goal g) {
	float3 a = p.e[0] * 16.0 - g.lo, b = p.e[1] * 16.0 - g.hi, c = p.e[1] * 16.0 - g.lo, d = p.e[0] * 16.0 - g.hi;
	return min(dot(g.trust, a * a + b * b), dot(g.trust, c * c + d * d));
}
// The form that comes closest to the goal.
bool place(Way y, Goal g, inout uint v[6]) {
	float best = 1e30;
	for (uint m = 0; m < (y.two ? 9 : 6); m++) {
		Values o;
		if (y.two) {
			o = pack11(m, g.lo, g.hi);
		} else {
			o = pack7(m, g.hi, g.down);
		}
		for (uint i = 0; i < 6; i++) {
			o.v[i] = NEAREST[y.near * 256 + o.v[i]] & 255;
		}
		Pair p = decode(y, o.v);
		if (!finite(p)) {
			continue;
		}
		float e = distance(p, g);
		if (e < best) {
			best = e;
			v = o.v;
		}
	}
	return best < 1e30;
}
struct Line {
	float t[16];
	float rest;
}; // each texel's place along the main direction, from 0 to 1, and what the direction misses
Line line(uint mask) {
	float3 m = 0;
	float n = 0;
	for (uint i = 0; i < 16; i++) {
		if (bit(mask, i) != 0) {
			m += L[i];
			n += 1;
		}
	}
	m /= n;
	float3 c0 = 0, c1 = 0, c2 = 0;
	for (uint i = 0; i < 16; i++) {
		if (bit(mask, i) != 0) {
			float3 d = L[i] - m;
			c0 += d.x * d;
			c1 += d.y * d;
			c2 += d.z * d;
		}
	}
	float3 ax = c0;
	if (dot(c1, c1) > dot(ax, ax)) {
		ax = c1;
	}
	if (dot(c2, c2) > dot(ax, ax)) {
		ax = c2;
	}
	for (uint i = 0; i < 6; i++) {
		float l = dot(ax, ax);
		if (l < 1e-20) {
			break;
		}
		ax /= sqrt(l);
		ax = float3(dot(c0, ax), dot(c1, ax), dot(c2, ax));
	}
	float l = dot(ax, ax);
	ax = l < 1e-20 ? float3(0.57735) : ax / sqrt(l);
	if (dot(ax, float3(1)) < 0) {
		ax = -ax;
	}
	Line o;
	o.rest = c0.x + c1.y + c2.z - dot(ax, float3(dot(c0, ax), dot(c1, ax), dot(c2, ax)));
	float a = 1e30, b = -1e30;
	for (uint i = 0; i < 16; i++) {
		o.t[i] = dot(L[i] - m, ax);
		if (bit(mask, i) != 0) {
			a = min(a, o.t[i]);
			b = max(b, o.t[i]);
		}
	}
	for (uint i = 0; i < 16; i++) {
		o.t[i] = b - a < 1e-9 ? 0 : saturate((o.t[i] - a) / (b - a));
	}
	return o;
}
Fit solve(Way y, uint part, float t[16]) {
	Fit best;
	best.err = 1e30;
	for (uint i = 0; i < 16; i++) {
		best.w[i] = 0;
	}
	for (uint i = 0; i < 12; i++) {
		best.v[i / 6][i % 6] = 0;
	}
	for (uint r = 0; r < 4; r++) {
		Fit f = best;
		if (!place(y, aim(y, ~part & 0xffff, t), f.v[0]) ||
				(part != 0 && !place(y, aim(y, part & 0xffff, t), f.v[1]))) {
			break;
		}
		assign(y, part, f);
		if (f.err >= best.err) {
			break;
		}
		best = f;
		for (uint i = 0; i < 16; i++) {
			t[i] = WEIGHTS[y.weights * 16 - 16 + best.w[i]] / 64.0;
		}
	}
	return best;
}
void polish(Way y, uint part, inout Fit best) { // single steps on each value
	uint n = y.two ? 6 : 4;
	for (uint pass = 0; pass < 4 && best.err > 0; pass++) {
		float before = best.err;
		for (uint p = 0; p < (part == 0 ? 1 : 2); p++) {
			for (uint c = 0; c < n; c++) {
				for (int s = -1; s < 2; s += 2) {
					Fit f = best;
					uint v = best.v[p][c], k = v;
					for (int d = 1; d < 9 && k == v; d++) {
						k = NEAREST[y.near * 256 + uint(clamp(int(v) + s * d, 0, 255))] & 255;
					}
					if (k == v) {
						continue;
					}
					f.v[p][c] = k;
					assign(y, part, f);
					if (f.err < best.err) {
						best = f;
					}
				}
			}
		}
		if (best.err >= before * 0.999) {
			break;
		}
	}
}

void put(inout uint4 o, inout uint at, uint v, uint n) {
	if (n == 0) {
		return;
	}
	uint i = at >> 5, s = at & 31;
	o[i] |= v << s;
	if (s + n > 32) {
		o[i + 1] |= v >> (32 - s);
	}
	at += n;
}
// ASTC's integer sequence: bits alone, or bits mixed with five trits or three quints at a time.
void sequence(inout uint4 o, inout uint at, uint v[16], uint n, uint bits, uint base) {
	static const uint T[5] = { 2, 2, 1, 2, 1 }, U[3] = { 3, 2, 2 };
	uint low = (1u << bits) - 1, group = base == 3 ? 5 : base == 5 ? 3
																   : 1;
	for (uint i = 0; i < n; i += group) {
		uint t = 0, m = 1;
		for (uint k = 0; k < group && i + k < n; k++) {
			t += (v[i + k] >> bits) * m;
			m *= base;
		}
		t = base == 3 ? TRITS[t] : base == 5 ? QUINTS[t]
											 : 0;
		for (uint k = 0; k < group && i + k < n; k++) {
			put(o, at, v[i + k] & low, bits);
			uint b = base == 3 ? T[k] : base == 5 ? U[k]
												  : 0;
			put(o, at, t & ((1u << b) - 1), b);
			t >>= b;
		}
	}
}
uint4 write(Way y, uint part, Fit f) {
	static const uint BITS[9] = { 0, 0, 2, 0, 1, 3, 1, 2, 4 }, BASE[9] = { 0, 3, 1, 5, 3, 1, 5, 3, 1 },
					  EB[6] = { 3, 6, 4, 7, 6, 8 }, EK[6] = { 5, 1, 5, 1, 3, 1 };
	uint4 o = 0, w = 0;
	uint at = 0, p = y.weights >= 6 ? y.weights - 4 : y.weights + 2, parts = part == 0 ? 1 : 2, mode = y.two ? 11 : 7,
		 n = y.two ? 6 : 4;
	put(o, at, (y.weights >= 6 ? 1u << 9 : 0) | 2u << 5 | (p & 1) << 4 | p >> 1, 11);
	put(o, at, parts - 1, 2);
	if (parts == 2) {
		put(o, at, part >> 16, 10);
		put(o, at, mode << 2, 6);
	} else {
		put(o, at, mode, 4);
	}
	uint v[16];
	for (uint i = 0; i < 16; i++) {
		v[i] = 0;
	}
	for (uint s = 0; s < parts; s++) {
		for (uint i = 0; i < n; i++) {
			v[s * n + i] = NEAREST[y.near * 256 + f.v[s][i]] >> 8;
		}
	}
	sequence(o, at, v, n * parts, EB[y.near], EK[y.near]);
	at = 0;
	sequence(w, at, f.w, 16, BITS[y.weights], BASE[y.weights]);
	return o | reversebits(w.wzyx);
}

[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
	uint W = par[0], H = par[1], bw = (W + 3) / 4, bh = (H + 3) / 4, y = id.y + par[2];
	if (id.x >= bw || y >= bh) {
		return;
	}
	uint3 first = 0;
	bool flat = true;
	for (uint i = 0; i < 16; i++) {
		uint at = (min(H - 1, y * 4 + i / 4) * W + min(W - 1, id.x * 4 + i % 4)) * 3;
		uint3 h;
		float3 x;
		for (uint c = 0; c < 3; c++) {
			h[c] = src[(at + c) >> 1] >> ((at + c & 1) * 16) & 0xffff;
			x[c] = number(h[c]);
			Q[i][c] = scale(h[c]);
		}
		L[i] = log2(x + BIAS);
		float3 s = x / (x + BIAS) + 0.01;
		S[i] = s * s;
		if (i == 0) {
			first = h;
		}
		flat = flat && all(h == first);
	}
	uint4 o = uint4(0xfffffffc, 0xffffffff, first.x | first.y << 16, first.z | 0x3c000000);
	if (!flat) {
		static const Way ONE[3] = { { true, 8, 4 }, { true, 7, 5 }, { false, 8, 5 } };
		static const Way TWO[6] = { { false, 5, 2 }, { false, 4, 3 }, { false, 3, 4 },
			{ false, 2, 5 }, { true, 2, 0 }, { true, 1, 1 } };
		Way way = ONE[0];
		uint part = 0;
		Line whole = line(0xffff);
		Fit best;
		best.err = 1e30;
		for (uint i = 0; i < 3; i++) {
			Fit f = solve(ONE[i], 0, whole.t);
			if (f.err < best.err) {
				best = f;
				way = ONE[i];
			}
		}
		// Two parts help where a block holds two materials. Look closely at the partitions whose parts are closest to
		// straight lines.
		float rest[TRIES];
		uint which[TRIES];
		for (uint k = 0; k < TRIES; k++) {
			rest[k] = 1e30;
			which[k] = 0;
		}
		for (uint i = 0; i < 27; i++) {
			uint p = PARTS[i];
			float r = line(p & 0xffff).rest + line(~p & 0xffff).rest;
			for (uint k = 0; k < TRIES; k++) {
				if (r < rest[k]) {
					float a = rest[k];
					uint b = which[k];
					rest[k] = r;
					which[k] = p;
					r = a;
					p = b;
				}
			}
		}
		for (uint k = 0; k < TRIES; k++) {
			Line a = line(~which[k] & 0xffff), b = line(which[k] & 0xffff);
			float t[16];
			for (uint i = 0; i < 16; i++) {
				t[i] = bit(which[k], i) != 0 ? b.t[i] : a.t[i];
			}
			for (uint i = 0; i < 6; i++) {
				Fit f = solve(TWO[i], which[k], t);
				if (f.err < best.err) {
					best = f;
					way = TWO[i];
					part = which[k];
				}
			}
		}
		polish(way, part, best);
		o = write(way, part, best);
	}
	uint n = y * bw + id.x;
	if (par[4] == 1) {
		n = y * bw + (id.x + 1) % bw; // the control shifts each row by one block
	}
	dst[n] = o;
}
