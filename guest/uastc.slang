// SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
// SPDX-License-Identifier: MIT
// UASTC LDR 4x4: colour uses modes 0, 1, 5, 8, 18; two-channel data (R,R,R,G) uses modes 8, 15, 17;
// colour with alpha uses modes 8, 12, 14, and the two-channel modes where a block is grey. ETC hints are left zero.
[[vk::binding(0, 0)]] StructuredBuffer<uint> src;
[[vk::binding(1, 0)]] RWStructuredBuffer<uint4> dst;
[[vk::binding(2, 0)]] StructuredBuffer<uint> par; // width, height, first block row, kind, control
#include "table.slang"
static const uint W2[4] = { 0, 21, 43, 64 };
static const uint W3[8] = { 0, 9, 18, 27, 37, 46, 55, 64 };
static const uint W4[16] = { 0, 4, 8, 12, 17, 21, 25, 29, 35, 39, 43, 47, 52, 56, 60, 64 };
int weight(uint bits, uint i) {
	return bits == 2 ? W2[i] : bits == 3 ? W3[i]
			: bits == 4					 ? W4[i]
										 : int(i < 16 ? i * 2 : i * 2 + 2);
}
int levels(uint k) {
	return k == 0 ? 256 : k == 1 ? 32
								 : 192;
}
int value(uint k, int i) {
	return k == 0 ? i : k == 1 ? (i << 3 | i >> 2)
							   : int(S192[i] & 255);
}
vector<int, N> values<let N : int>(uint k, vector<int, N> i) {
	vector<int, N> v;
	for (int c = 0; c < N; c++) {
		v[c] = value(k, i[c]);
	}
	return v;
}
struct Fit<let N : int> {
	vector<int, N> e[2];
	uint w[16];
	uint err;
};
void assign<let N : int>(vector<int, N> p[16], uint bits, uint k, inout Fit<N> f) {
	vector<int, N> a = values<N>(k, f.e[0]) * 257, b = values<N>(k, f.e[1]) * 257;
	uint n = 1u << bits;
	vector<int, N> c[32];
	for (uint i = 0; i < n; i++) {
		int w = weight(bits, i);
		c[i] = (a * (64 - w) + b * w + 32) >> 14;
	}
	f.err = 0;
	for (uint t = 0; t < 16; t++) {
		uint best = 0xffffffffu;
		for (uint i = 0; i < n; i++) {
			vector<int, N> d = c[i] - p[t];
			uint e = uint(dot(d, d));
			if (e < best) {
				best = e;
				f.w[t] = i;
			}
		}
		f.err += best;
	}
}
vector<int, N> quant<let N : int>(uint k, vector<float, N> v) {
	int n = levels(k);
	return clamp(vector<int, N>(round(v * (n - 1) / 255.0)), vector<int, N>(0), vector<int, N>(n - 1));
}
Fit<N> solve<let N : int>(vector<int, N> p[16], uint channels, uint bits, uint k) {
	vector<float, N> m = 0;
	for (uint i = 0; i < 16; i++) {
		m += p[i];
	}
	m /= 16;
	vector<float, N> cv[N];
	for (int c = 0; c < N; c++) {
		cv[c] = 0;
	}
	for (uint i = 0; i < 16; i++) {
		vector<float, N> d = p[i] - m;
		for (int c = 0; c < N; c++) {
			cv[c] += d[c] * d;
		}
	}
	vector<float, N> ax = cv[0];
	for (int c = 1; c < N; c++) {
		if (dot(cv[c], cv[c]) > dot(ax, ax)) {
			ax = cv[c];
		}
	}
	for (uint i = 0; i < 8; i++) {
		float l = dot(ax, ax);
		if (l < 1e-9) {
			break;
		}
		vector<float, N> u = ax / sqrt(l);
		for (int c = 0; c < N; c++) {
			ax[c] = dot(cv[c], u);
		}
	}
	float l = dot(ax, ax);
	ax = l < 1e-9 ? vector<float, N>(0) : ax / sqrt(l);
	float a = 1e9, b = -1e9;
	for (uint i = 0; i < 16; i++) {
		float d = dot(p[i] - m, ax);
		a = min(a, d);
		b = max(b, d);
	}
	Fit<N> best;
	best.e[0] = quant<N>(k, m + ax * a);
	best.e[1] = quant<N>(k, m + ax * b);
	assign<N>(p, bits, k, best);
	Fit<N> cur = best;
	for (uint r = 0; r < 4; r++) { // least squares on the chosen weights
		float aa = 0, ab = 0, bb = 0;
		vector<float, N> pa = 0, pb = 0;
		for (uint i = 0; i < 16; i++) {
			float w = weight(bits, cur.w[i]) / 64.0, v = 1 - w;
			aa += v * v;
			ab += v * w;
			bb += w * w;
			pa += v * p[i];
			pb += w * p[i];
		}
		float det = aa * bb - ab * ab;
		if (abs(det) < 1e-5) {
			break;
		}
		cur.e[0] = quant<N>(k, (pa * bb - pb * ab) / det);
		cur.e[1] = quant<N>(k, (pb * aa - pa * ab) / det);
		assign<N>(p, bits, k, cur);
		if (cur.err < best.err) {
			best = cur;
		} else {
			break;
		}
	}
	for (uint pass = 0; pass < 3 && best.err > 0; pass++) { // single steps on each endpoint value
		uint before = best.err;
		for (uint c = 0; c < channels; c++) {
			for (uint s = 0; s < 8; s++) {
				Fit<N> t = best;
				if (s < 4) {
					t.e[s & 1][c] += (s & 2) != 0 ? 1 : -1;
				} else {
					t.e[0][c] += (s & 1) != 0 ? 1 : -1;
					t.e[1][c] += (s & 2) != 0 ? 1 : -1;
				}
				if (min(t.e[0][c], t.e[1][c]) < 0 || max(t.e[0][c], t.e[1][c]) >= levels(k)) {
					continue;
				}
				assign<N>(p, bits, k, t);
				if (t.err < best.err) {
					best = t;
				}
			}
		}
		if (best.err == before) {
			break;
		}
	}
	return best;
}
void put(inout uint4 o, inout uint at, uint v, uint n) {
	uint i = at >> 5, s = at & 31;
	o[i] |= v << s;
	if (s + n > 32) {
		o[i + 1] |= v >> (32 - s);
	}
	at += n;
}
void anchor<let N : int>(inout Fit<N> f, uint bits) {
	if ((f.w[0] >> (bits - 1)) != 0) {
		vector<int, N> t = f.e[0];
		f.e[0] = f.e[1];
		f.e[1] = t;
		for (uint i = 0; i < 16; i++) {
			f.w[i] = (1u << bits) - 1 - f.w[i];
		}
	}
}
[shader("compute")][numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
	uint W = par[0], H = par[1], bw = (W + 3) / 4, bh = (H + 3) / 4, y = id.y + par[2];
	if (id.x >= bw || y >= bh) {
		return;
	}
	int3 p[16];
	int3 q[16];
	int4 r[16];
	uint first = 0;
	bool flat = true, grey = true;
	for (uint i = 0; i < 16; i++) {
		uint v = src[min(H - 1, y * 4 + i / 4) * W + min(W - 1, id.x * 4 + i % 4)];
		if (i == 0) {
			first = v;
		}
		flat = flat && v == first;
		p[i] = int3(v & 255, v >> 8 & 255, v >> 16 & 255);
		q[i] = int3(v & 255, v >> 24, 0);
		r[i] = int4(p[i], v >> 24);
		grey = grey && p[i].x == p[i].y && p[i].x == p[i].z;
	}
	uint4 o = 0;
	uint at = 0;
	if (flat) {
		put(o, at, 0x17, 5);
		put(o, at, first, 32);
	} else if (par[3] == 0) {
		Fit<3> f = solve<3>(p, 3, 4, 2);
		uint mode = 0, bits = 4, k = 2;
		Fit<3> g = solve<3>(p, 3, 3, 0);
		if (g.err < f.err) {
			f = g;
			mode = 5;
			bits = 3;
			k = 0;
		}
		g = solve<3>(p, 3, 2, 0);
		if (g.err < f.err) {
			f = g;
			mode = 1;
			bits = 2;
			k = 0;
		}
		g = solve<3>(p, 3, 5, 1);
		if (g.err < f.err) {
			f = g;
			mode = 18;
			bits = 5;
			k = 1;
		}
		anchor<3>(f, bits);
		if (mode == 0) {
			put(o, at, 0x1, 4);
		} else if (mode == 5) {
			put(o, at, 0xB, 5);
		} else if (mode == 1) {
			put(o, at, 0x35, 6);
		} else {
			put(o, at, 0x9, 4);
		}
		at += 15;
		if (k == 2) {
			uint t = 0, m = 1;
			for (uint i = 0; i < 5; i++) {
				t += (S192[f.e[i & 1][i >> 1]] >> 14) * m;
				m *= 3;
			}
			put(o, at, t, 8);
			put(o, at, S192[f.e[1].z] >> 14, 2);
			for (uint i = 0; i < 6; i++) {
				put(o, at, S192[f.e[i & 1][i >> 1]] >> 8 & 63, 6);
			}
		} else {
			for (uint i = 0; i < 6; i++) {
				put(o, at, f.e[i & 1][i >> 1], k == 0 ? 8 : 5);
			}
		}
		for (uint i = 0; i < 16; i++) {
			put(o, at, f.w[i], i == 0 ? bits - 1 : bits);
		}
	} else if (par[3] == 2 && !grey) {
		Fit<4> f = solve<4>(r, 4, 3, 2), g = solve<4>(r, 4, 2, 0);
		bool trits = f.err <= g.err;
		uint bits = trits ? 3 : 2;
		if (!trits) {
			f = g;
		}
		anchor<4>(f, bits);
		if (trits) {
			put(o, at, 0x6, 3);
			at += 17;
			uint t = 0, m = 1, i;
			for (i = 0; i < 5; i++) {
				t += (S192[f.e[i & 1][i >> 1]] >> 14) * m;
				m *= 3;
			}
			put(o, at, t, 8);
			t = 0;
			m = 1;
			for (i = 5; i < 8; i++) {
				t += (S192[f.e[i & 1][i >> 1]] >> 14) * m;
				m *= 3;
			}
			put(o, at, t, 5);
			for (i = 0; i < 8; i++) {
				put(o, at, S192[f.e[i & 1][i >> 1]] >> 8 & 63, 6);
			}
		} else {
			put(o, at, 0xD, 5);
			at += 23;
			for (uint i = 0; i < 8; i++) {
				put(o, at, f.e[i & 1][i >> 1], 8);
			}
		}
		for (uint i = 0; i < 16; i++) {
			put(o, at, f.w[i], i == 0 ? bits - 1 : bits);
		}
	} else {
		int3 u[16];
		int3 v[16];
		for (uint i = 0; i < 16; i++) {
			u[i] = int3(q[i].x, 0, 0);
			v[i] = int3(q[i].y, 0, 0);
		}
		Fit<3> f = solve<3>(q, 2, 4, 0), a = solve<3>(u, 1, 2, 0), b = solve<3>(v, 1, 2, 0);
		if (a.err + b.err < f.err) {
			anchor<3>(a, 2);
			anchor<3>(b, 2);
			put(o, at, 0x25, 6);
			at += 15;
			put(o, at, 16, 8);
			put(o, at, a.e[0].x, 8);
			put(o, at, a.e[1].x, 8);
			put(o, at, b.e[0].x, 8);
			put(o, at, b.e[1].x, 8);
			for (uint i = 0; i < 16; i++) {
				put(o, at, a.w[i], i == 0 ? 1 : 2);
				put(o, at, b.w[i], i == 0 ? 1 : 2);
			}
		} else {
			anchor<3>(f, 4);
			put(o, at, 0x5, 7);
			at += 15;
			put(o, at, 16, 8);
			for (uint i = 0; i < 4; i++) {
				put(o, at, f.e[i & 1][i >> 1], 8);
			}
			for (uint i = 0; i < 16; i++) {
				put(o, at, f.w[i], i == 0 ? 3 : 4);
			}
		}
	}
	uint n = y * bw + id.x;
	if (par[4] == 1) {
		n = y * bw + (id.x + 1) % bw; // the control shifts each row by one block
	}
	dst[n] = o;
}
