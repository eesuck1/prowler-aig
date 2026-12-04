#ifndef EE_SIMD_H
#define EE_SIMD_H

#include "ee_nodes.h"
#include "immintrin.h"

#define EE_LUT_MAX_ARITY    (6)

static void ee_kernel_nand(u64* out, const u64* a, const u64* b, u32 words)
{
	u32     w    = 0;
	__m256i ones = _mm256_set1_epi64x(-1);

	for (; w + 4 <= words; w += 4)
	{
		__m256i x = _mm256_loadu_si256((const __m256i*)(a + w));
		__m256i y = _mm256_loadu_si256((const __m256i*)(b + w));

		_mm256_storeu_si256((__m256i*)(out + w), _mm256_xor_si256(_mm256_and_si256(x, y), ones));
	}

	for (; w < words; w++)
		out[w] = ~(a[w] & b[w]);
}

static void ee_kernel_and(u64* out, const u64* a, const u64* b, u32 words)
{
	u32 w = 0;

	for (; w + 4 <= words; w += 4)
		_mm256_storeu_si256((__m256i*)(out + w), _mm256_and_si256(_mm256_loadu_si256((const __m256i*)(a + w)), _mm256_loadu_si256((const __m256i*)(b + w))));

	for (; w < words; w++)
		out[w] = a[w] & b[w];
}

static u64 ee_lut_word(u64 table, u32 arity, const u64* const* x, u32 w)
{
	u64 result = 0;

	for (u32 q = 0; q < (1u << arity); q++)
	{
		if (((table >> q) & 1) == 0)
			continue;

		u64 term = ~0ull;

		for (u32 k = 0; k < arity; k++)
			term &= ((q >> k) & 1) ? x[k][w] : ~x[k][w];

		result |= term;
	}

	return result;
}

static void ee_kernel_lut(u64* out, u64 table, u32 arity, const u64* const* x, u32 words)
{
	u32     w    = 0;
	__m256i ones = _mm256_set1_epi64x(-1);

	assert(arity <= EE_LUT_MAX_ARITY);

	for (; w + 4 <= words; w += 4)
	{
		__m256i v[EE_LUT_MAX_ARITY];
		__m256i nv[EE_LUT_MAX_ARITY];
		__m256i result = _mm256_setzero_si256();

		for (u32 k = 0; k < arity; k++)
		{
			v[k]  = _mm256_loadu_si256((const __m256i*)(x[k] + w));
			nv[k] = _mm256_xor_si256(v[k], ones);
		}

		for (u32 q = 0; q < (1u << arity); q++)
		{
			if (((table >> q) & 1) == 0)
				continue;

			__m256i term = ones;

			for (u32 k = 0; k < arity; k++)
				term = _mm256_and_si256(term, ((q >> k) & 1) ? v[k] : nv[k]);

			result = _mm256_or_si256(result, term);
		}

		_mm256_storeu_si256((__m256i*)(out + w), result);
	}

	for (; w < words; w++)
		out[w] = ee_lut_word(table, arity, x, w);
}

static void ee_kernel_not(u64* out, const u64* in, u32 words)
{
	u32     w    = 0;
	__m256i ones = _mm256_set1_epi64x(-1);

	for (; w + 4 <= words; w += 4)
		_mm256_storeu_si256((__m256i*)(out + w), _mm256_xor_si256(_mm256_loadu_si256((const __m256i*)(in + w)), ones));

	for (; w < words; w++)
		out[w] = ~in[w];
}

static void ee_kernel_copy(u64* out, const u64* in, u32 words)
{
	memcpy(out, in, words * sizeof(u64));
}

static bool ee_kernel_gate(u64* out, const u64* a, const u64* b, u64 fa, u64 fb, u64 invert, const u64* old, u32 words)
{
	u32     w    = 0;
	u64     rest = 0;
	__m256i va   = _mm256_set1_epi64x((s64)fa);
	__m256i vb   = _mm256_set1_epi64x((s64)fb);
	__m256i vi   = _mm256_set1_epi64x((s64)invert);
	__m256i diff = _mm256_setzero_si256();

	for (; w + 4 <= words; w += 4)
	{
		__m256i x = _mm256_xor_si256(_mm256_loadu_si256((const __m256i*)(a + w)), va);
		__m256i y = _mm256_xor_si256(_mm256_loadu_si256((const __m256i*)(b + w)), vb);
		__m256i z = _mm256_xor_si256(_mm256_and_si256(x, y), vi);

		_mm256_storeu_si256((__m256i*)(out + w), z);

		if (old != NULL)
			diff = _mm256_or_si256(diff, _mm256_xor_si256(z, _mm256_loadu_si256((const __m256i*)(old + w))));
	}

	for (; w < words; w++)
	{
		out[w] = ((a[w] ^ fa) & (b[w] ^ fb)) ^ invert;

		if (old != NULL)
			rest |= out[w] ^ old[w];
	}

	return old == NULL || rest != 0 || !_mm256_testz_si256(diff, diff);
}

static u32 ee_kernel_mask(const u8* flags, u32 count)
{
	u32 mask = 0;

	if (count >= 32)
		return ~(u32)_mm256_movemask_epi8(_mm256_cmpeq_epi8(_mm256_loadu_si256((const __m256i*)flags), _mm256_setzero_si256()));

	for (u32 i = 0; i < count; i++)
		mask |= (u32)(flags[i] != 0) << i;

	return mask;
}

static u32 ee_kernel_errors(const u64* column, const u64* target, u64 flip, u64 last_mask, u32 words)
{
	u32     w      = 0;
	u32     errors = 0;
	__m256i vf     = _mm256_set1_epi64x((s64)flip);
	__m256i low    = _mm256_set1_epi8(0x0F);
	__m256i table  = _mm256_setr_epi8(0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4, 0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4);
	__m256i sum    = _mm256_setzero_si256();

	assert(words > 0);

	for (; w + 5 <= words; w += 4)
	{
		__m256i x  = _mm256_xor_si256(_mm256_xor_si256(_mm256_loadu_si256((const __m256i*)(column + w)), _mm256_loadu_si256((const __m256i*)(target + w))), vf);
		__m256i lo = _mm256_shuffle_epi8(table, _mm256_and_si256(x, low));
		__m256i hi = _mm256_shuffle_epi8(table, _mm256_and_si256(_mm256_srli_epi16(x, 4), low));

		sum = _mm256_add_epi64(sum, _mm256_sad_epu8(_mm256_add_epi8(lo, hi), _mm256_setzero_si256()));
	}

	errors += (u32)(_mm256_extract_epi64(sum, 0) + _mm256_extract_epi64(sum, 1) + _mm256_extract_epi64(sum, 2) + _mm256_extract_epi64(sum, 3));

	for (; w + 1 < words; w++)
		errors += (u32)_mm_popcnt_u64(column[w] ^ target[w] ^ flip);

	errors += (u32)_mm_popcnt_u64((column[words - 1] ^ target[words - 1] ^ flip) & last_mask);

	return errors;
}

#endif // EE_SIMD_H
