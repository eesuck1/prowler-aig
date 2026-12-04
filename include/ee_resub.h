#ifndef EE_RESUB_H
#define EE_RESUB_H

#include "ee_rewrite.h"

#ifndef EE_RESUB
#define EE_RESUB          (1)
#endif
#define EE_RESUB_PASSES   (8)
#define EE_RESUB_LITERALS (128)
#define EE_RESUB_SIGNALS  (EE_REWRITE_SIGNALS)

typedef struct Resub
{
	LocalAig aig;
	LocalAig saved;
	LocalAig temp;
	u32      words;
	u64*     columns;
	u64*     flipped;
	u64*     literals;
	u64*     care;
	u64*     on;
	u64*     off;
	u8       tfo[EE_RESUB_SIGNALS];
	u32      refs[EE_RESUB_SIGNALS];
	u32      freed[EE_RESUB_SIGNALS];
	u32      kept[EE_RESUB_SIGNALS];
	u32      lits[EE_RESUB_LITERALS];
	u32      slots[EE_REWRITE_SLOTS];
	u32      map[EE_REWRITE_SIGNALS];
	u32      mark;
	u32      stamp;
	u32      zero;
	u32      one;
} Resub;

static Resub* ee_resub_new(const Task* task)
{
	Resub* rs    = (Resub*)calloc(1, sizeof(Resub));
	u32    words = task->words;

	assert(rs != NULL);

	rs->words    = words;
	rs->columns  = (u64*)malloc((size_t)EE_RESUB_SIGNALS * words * sizeof(u64));
	rs->flipped  = (u64*)malloc((size_t)EE_RESUB_SIGNALS * words * sizeof(u64));
	rs->literals = (u64*)malloc((size_t)EE_RESUB_LITERALS * words * sizeof(u64));
	rs->care     = (u64*)malloc((size_t)3 * words * sizeof(u64));
	rs->on       = rs->care + words;
	rs->off      = rs->on + words;

	assert(rs->columns != NULL && rs->flipped != NULL && rs->literals != NULL && rs->care != NULL);

	return rs;
}

static void ee_resub_free(Resub* rs)
{
	free(rs->columns);
	free(rs->flipped);
	free(rs->literals);
	free(rs->care);
	free(rs);
}

static bool ee_resub_prepare(Resub* rs, const Task* task)
{
	const LocalAig* aig   = &rs->aig;
	u32             total = 1 + aig->inputs + aig->count;
	bool            right = true;

	assert(aig->inputs == task->input_bits && total <= EE_RESUB_SIGNALS);

	ee_local_columns(aig, task, rs->columns);

	memset(rs->refs, 0, total * sizeof(u32));

	for (u32 i = 0; i < aig->count; i++)
	{
		rs->refs[aig->fan[i][0] >> 1] += 1;
		rs->refs[aig->fan[i][1] >> 1] += 1;
	}

	for (u32 j = 0; j < aig->output_count; j++)
	{
		rs->refs[aig->outputs[j] >> 1] += 1;
		right                           = right && ee_local_wrong(aig, task, rs->columns, j) == 0;
	}

	return right;
}

static void ee_resub_care(Resub* rs, const Task* task, u32 g)
{
	const LocalAig* aig     = &rs->aig;
	const u64*      columns = rs->columns;
	u64*            flipped = rs->flipped;
	u32             words   = rs->words;
	u32             n       = aig->inputs;

	assert(g > n && g <= n + aig->count);

	memset(rs->tfo, 0, (size_t)(1 + n + aig->count));

	rs->tfo[g] = 3;

	for (u32 w = 0; w < words; w++)
		flipped[(size_t)g * words + w] = ~columns[(size_t)g * words + w];

	for (u32 i = g - n; i < aig->count; i++)
	{
		u32 s  = n + 1 + i;
		u32 fa = aig->fan[i][0];
		u32 fb = aig->fan[i][1];
		u32 ta = rs->tfo[fa >> 1];
		u32 tb = rs->tfo[fb >> 1];

		assert((fa >> 1) < s && (fb >> 1) < s);

		if (((ta | tb) & 1u) == 0)
			continue;

		rs->tfo[s] = 1;

		if (((ta | tb) & 2u) == 0)
			continue;

		const u64* a    = ((ta & 2u) ? flipped : columns) + (size_t)(fa >> 1) * words;
		const u64* b    = ((tb & 2u) ? flipped : columns) + (size_t)(fb >> 1) * words;
		const u64* old  = columns + (size_t)s * words;
		u64*       out  = flipped + (size_t)s * words;
		u64        xa   = (fa & 1u) ? ~0ull : 0;
		u64        xb   = (fb & 1u) ? ~0ull : 0;
		u64        diff = 0;

		for (u32 w = 0; w < words; w++)
		{
			out[w]  = (a[w] ^ xa) & (b[w] ^ xb);
			diff   |= out[w] ^ old[w];
		}

		if (diff != 0)
			rs->tfo[s] = 3;
	}

	memset(rs->care, 0, (size_t)words * sizeof(u64));

	for (u32 j = 0; j < aig->output_count; j++)
	{
		u32 s = aig->outputs[j] >> 1;

		if ((rs->tfo[s] & 2u) == 0)
			continue;

		for (u32 w = 0; w < words; w++)
			rs->care[w] |= flipped[(size_t)s * words + w] ^ columns[(size_t)s * words + w];
	}

	rs->care[words - 1] &= task->last_mask;
}

static u32 ee_resub_deref(Resub* rs, u32 signal)
{
	const LocalAig* aig   = &rs->aig;
	u32             count = 1;
	u32             i     = signal - aig->inputs - 1;

	rs->freed[signal] = rs->mark;

	for (u32 k = 0; k < 2; k++)
	{
		u32 child = aig->fan[i][k] >> 1;

		if (child <= aig->inputs)
			continue;

		assert(rs->refs[child] > 0);

		rs->refs[child] -= 1;

		if (rs->refs[child] == 0)
			count += ee_resub_deref(rs, child);
	}

	return count;
}

static void ee_resub_reref(Resub* rs, u32 signal)
{
	const LocalAig* aig = &rs->aig;
	u32             i   = signal - aig->inputs - 1;

	for (u32 k = 0; k < 2; k++)
	{
		u32 child = aig->fan[i][k] >> 1;

		if (child <= aig->inputs)
			continue;

		if (rs->refs[child] == 0)
			ee_resub_reref(rs, child);

		rs->refs[child] += 1;
	}
}

static u32 ee_resub_keep(Resub* rs, u32 signal)
{
	const LocalAig* aig = &rs->aig;

	if (signal <= aig->inputs || rs->freed[signal] != rs->mark || rs->kept[signal] == rs->stamp)
		return 0;

	u32 i = signal - aig->inputs - 1;

	rs->kept[signal] = rs->stamp;

	return 1 + ee_resub_keep(rs, aig->fan[i][0] >> 1) + ee_resub_keep(rs, aig->fan[i][1] >> 1);
}

static bool ee_resub_pair(const u64* a, const u64* b, const u64* off, u32 words)
{
	for (u32 w = 0; w < words; w++)
		if ((a[w] & b[w] & off[w]) != 0)
			return false;

	return true;
}

static bool ee_resub_apply(Resub* rs, const Task* task, u32 g, u32 la, u32 lb, bool pair)
{
	LocalAig* aig    = &rs->aig;
	u32       before = aig->count;
	u32       gi     = g - aig->inputs - 1;

	ee_rewrite_copy(&rs->saved, aig);

	if (pair)
	{
		aig->fan[gi][0] = la;
		aig->fan[gi][1] = lb;
	}
	else
	{
		for (u32 i = 0; i < aig->count; i++)
			for (u32 k = 0; k < 2; k++)
				if ((aig->fan[i][k] >> 1) == g)
					aig->fan[i][k] = la ^ (aig->fan[i][k] & 1u);

		for (u32 j = 0; j < aig->output_count; j++)
			if ((aig->outputs[j] >> 1) == g)
				aig->outputs[j] = la ^ (aig->outputs[j] & 1u);
	}

	bool built = ee_rewrite_strash(aig, &rs->temp, rs->slots, rs->map);
	bool right = built && ee_resub_prepare(rs, task);

	assert(built && right);

	if (right && aig->count < before)
		return true;

	ee_rewrite_copy(aig, &rs->saved);

	bool again = ee_resub_prepare(rs, task);

	assert(again);

	(void)again;

	return false;
}

static bool ee_resub_node(Resub* rs, const Task* task, u32 g)
{
	const LocalAig* aig     = &rs->aig;
	const u64*      columns = rs->columns;
	const u64*      cg      = columns + (size_t)g * rs->words;
	u32             words   = rs->words;
	u32             total   = 1 + aig->inputs + aig->count;
	u32             count   = 0;
	s32             best    = 0;
	u32             la      = 0;
	u32             lb      = 0;
	bool            pair    = false;

	ee_resub_care(rs, task, g);

	for (u32 w = 0; w < words; w++)
	{
		rs->on[w]  = cg[w] & rs->care[w];
		rs->off[w] = ~cg[w] & rs->care[w];
	}

	rs->mark += 1;

	u32 freed = ee_resub_deref(rs, g);

	ee_resub_reref(rs, g);

	for (u32 s = 0; s < total; s++)
	{
		if ((rs->tfo[s] & 1u) != 0)
			continue;

		const u64* col = columns + (size_t)s * words;
		u64        d0  = 0;
		u64        d1  = 0;
		u64        c0  = 0;
		u64        c1  = 0;

		for (u32 w = 0; w < words && ((d0 == 0 || d1 == 0) || (c0 == 0 || c1 == 0)); w++)
		{
			d0 |= (col[w] ^ cg[w]) & rs->care[w];
			d1 |= ~(col[w] ^ cg[w]) & rs->care[w];
			c0 |= ~col[w] & rs->on[w];
			c1 |= col[w] & rs->on[w];
		}

		for (u32 p = 0; p < 2; p++)
		{
			if ((p == 0 ? d0 : d1) == 0)
			{
				rs->stamp += 1;

				s32 gain = (s32)freed - (s32)ee_resub_keep(rs, s);

				if (gain > best)
				{
					best = gain;
					la   = ee_local_lit(s, p);
					pair = false;
				}

				continue;
			}

			if (s == 0 || (p == 0 ? c0 : c1) != 0 || count == EE_RESUB_LITERALS || freed < 2)
				continue;

			u64* lit = rs->literals + (size_t)count * words;

			for (u32 w = 0; w < words; w++)
				lit[w] = col[w] ^ (p ? ~0ull : 0);

			rs->lits[count++] = ee_local_lit(s, p);
		}
	}

	for (u32 x = 0; x < count && best + 1 < (s32)freed; x++)
	{
		for (u32 y = x + 1; y < count; y++)
		{
			if ((rs->lits[x] >> 1) == (rs->lits[y] >> 1))
				continue;

			if (!ee_resub_pair(rs->literals + (size_t)x * words, rs->literals + (size_t)y * words, rs->off, words))
				continue;

			rs->stamp += 1;

			u32 keep = ee_resub_keep(rs, rs->lits[x] >> 1);

			keep += ee_resub_keep(rs, rs->lits[y] >> 1);

			s32 gain = (s32)freed - 1 - (s32)keep;

			if (gain > best)
			{
				best = gain;
				la   = rs->lits[x];
				lb   = rs->lits[y];
				pair = true;
			}
		}
	}

	if (best <= 0)
		return false;

	if (ee_resub_apply(rs, task, g, la, lb, pair))
	{
		rs->zero += !pair;
		rs->one  += pair;

		return true;
	}

	return false;
}

static u32 ee_resub_aig(LocalAig* aig, const Task* task, u32* zero, u32* one)
{
	Resub* rs   = ee_resub_new(task);
	u32    pass = 0;

	ee_rewrite_copy(&rs->aig, aig);

	bool ready = ee_rewrite_strash(&rs->aig, &rs->temp, rs->slots, rs->map) && ee_resub_prepare(rs, task);

	for (; ready && pass < EE_RESUB_PASSES; pass++)
	{
		u32 accepted = 0;

		for (u32 i = rs->aig.count; i-- > 0;)
		{
			if (i >= rs->aig.count)
				continue;

			accepted += ee_resub_node(rs, task, rs->aig.inputs + 1 + i);
		}

		if (accepted == 0)
			break;
	}

	if (ready)
		ee_rewrite_copy(aig, &rs->aig);

	*zero = rs->zero;
	*one  = rs->one;

	ee_resub_free(rs);

	return pass;
}

static bool ee_resub_run(Netlist* net, const Library* library, const Task* task)
{
	if (!EE_RESUB || !ee_net_flat(net) || ee_net_input_bits(net) != task->input_bits || !ee_net_correct(net, library, task))
		return false;

	Netlist*  result = (Netlist*)malloc(sizeof(Netlist));
	LocalAig* aig    = (LocalAig*)malloc(sizeof(LocalAig));
	u32       zero   = 0;
	u32       one    = 0;

	assert(result != NULL && aig != NULL);

	*result = *net;

	ee_local_from_net(aig, net);
	ee_resub_aig(aig, task, &zero, &one);
	ee_local_to_net(result, aig);

	bool better = zero + one > 0 && ee_net_correct(result, library, task) && ee_net_cost(result, library) < ee_net_cost(net, library);

	assert(zero + one == 0 || ee_net_correct(result, library, task));

	if (better)
		*net = *result;

	free(result);
	free(aig);

	return better;
}

#endif // EE_RESUB_H
