#ifndef EE_CEGIS_H
#define EE_CEGIS_H

#include "ee_nodes.h"
#include "ee_netlist.h"
#include "ee_library.h"
#include "ee_evolve.h"
#include "ee_mine.h"
#include "ee_sat.h"

#define EE_MITER_EQUAL      (0)
#define EE_MITER_DIFFER     (1)
#define EE_MITER_UNKNOWN    (-1)
#define EE_MITER_MISSING    (-2)
#define EE_MITER_BUDGET     (1000000)
#ifndef EE_SAMPLE_START
#define EE_SAMPLE_START     (1024)
#endif
#ifndef EE_SAMPLE_LIMIT
#define EE_SAMPLE_LIMIT     (8192)
#endif
#define EE_SAMPLE_PENDING   (256)
#define EE_SAMPLE_RANDOM    (0)
#define EE_SAMPLE_NEIGHBOUR (1)
#define EE_SAMPLE_PINNED    (2)
#define EE_PROOF_SLOTS      (4096)
#define EE_FRAIG_RANDOM     (8)
#define EE_FRAIG_CEX        (4)
#define EE_FRAIG_WORDS      (EE_FRAIG_RANDOM + EE_FRAIG_CEX)
#define EE_FRAIG_NODES      (2 * EE_NET_CAPACITY + EE_SAMPLE_MAX_BITS + 1)
#define EE_FRAIG_SLOTS      (8192)
#define EE_FRAIG_PROOF      (2000)
#define EE_FRAIG_TRIES      (4)

typedef struct Fraig
{
	u32       bits;
	u32       count;
	u32       fan[EE_FRAIG_NODES][2];
	u8        rep[EE_FRAIG_NODES];
	u64       sim[EE_FRAIG_NODES][EE_FRAIG_WORDS];
	u32       strash[EE_FRAIG_SLOTS][3];
	u32       classes[EE_FRAIG_SLOTS];
	u32       cex;
	u64       budget;
	u32       proved;
	u32       refuted;
	SatSolver solver;
} Fraig;

static s32 ee_fraig_sat(u32 lit)
{
	s32 var = (s32)(lit >> 1) + 1;

	return (lit & 1u) ? -var : var;
}

static u64 ee_fraig_word(const Fraig* fraig, u32 lit, u32 w)
{
	return fraig->sim[lit >> 1][w] ^ ((lit & 1u) ? ~0ull : 0);
}

static void ee_fraig_eval(Fraig* fraig, u32 id, u32 from, u32 to)
{
	for (u32 w = from; w < to; w++)
		fraig->sim[id][w] = ee_fraig_word(fraig, fraig->fan[id][0], w) & ee_fraig_word(fraig, fraig->fan[id][1], w);
}

static u32 ee_fraig_turn(const Fraig* fraig, u32 id)
{
	return (u32)(fraig->sim[id][0] & 1u);
}

static u64 ee_fraig_hash(const Fraig* fraig, u32 id)
{
	u64 flip = ee_fraig_turn(fraig, id) ? ~0ull : 0;
	u64 hash = 0x9E3779B97F4A7C15ull;

	for (u32 w = 0; w < EE_FRAIG_WORDS; w++)
		hash = ee_hash(hash, fraig->sim[id][w] ^ flip);

	return hash;
}

static bool ee_fraig_alike(const Fraig* fraig, u32 a, u32 b)
{
	u64 flip = (ee_fraig_turn(fraig, a) ^ ee_fraig_turn(fraig, b)) ? ~0ull : 0;

	for (u32 w = 0; w < EE_FRAIG_WORDS; w++)
		if ((fraig->sim[a][w] ^ fraig->sim[b][w]) != flip)
			return false;

	return true;
}

static u32 ee_fraig_find(const Fraig* fraig, u32 id)
{
	for (u32 slot = (u32)ee_fraig_hash(fraig, id) & (EE_FRAIG_SLOTS - 1); fraig->classes[slot] != 0; slot = (slot + 1) & (EE_FRAIG_SLOTS - 1))
		if (ee_fraig_alike(fraig, fraig->classes[slot] - 1, id))
			return fraig->classes[slot] - 1;

	return EE_SAT_NONE;
}

static void ee_fraig_insert(Fraig* fraig, u32 id)
{
	u32 slot = (u32)ee_fraig_hash(fraig, id) & (EE_FRAIG_SLOTS - 1);

	while (fraig->classes[slot] != 0)
		slot = (slot + 1) & (EE_FRAIG_SLOTS - 1);

	fraig->classes[slot] = id + 1;
}

static void ee_fraig_reclass(Fraig* fraig)
{
	memset(fraig->classes, 0, sizeof(fraig->classes));

	for (u32 id = 0; id < fraig->count; id++)
		if (fraig->rep[id])
			ee_fraig_insert(fraig, id);
}

static u64 ee_fraig_row(const Fraig* fraig, u32 w, u32 bit)
{
	u64 row = 0;

	for (u32 k = 0; k < fraig->bits; k++)
		row |= ((fraig->sim[1 + k][w] >> bit) & 1ull) << k;

	return row;
}

static bool ee_fraig_learn(Fraig* fraig, u64 row)
{
	if (fraig->cex == 64 * EE_FRAIG_CEX)
		return false;

	u32 w   = EE_FRAIG_RANDOM + fraig->cex / 64;
	u64 bit = 1ull << (fraig->cex % 64);

	for (u32 k = 0; k < fraig->bits; k++)
		fraig->sim[1 + k][w] |= ((row >> k) & 1ull) ? bit : 0;

	for (u32 id = 1 + fraig->bits; id < fraig->count; id++)
		ee_fraig_eval(fraig, id, w, w + 1);

	fraig->cex += 1;

	ee_fraig_reclass(fraig);

	return true;
}

static s32 ee_fraig_prove(Fraig* fraig, u32 id, u32 lit, u64* row)
{
	for (u32 side = 0; side < 2; side++)
	{
		u64 left = fraig->solver.conflicts < fraig->budget ? fraig->budget - fraig->solver.conflicts : 0;
		s32 a    = ee_fraig_sat(2 * id);
		s32 b    = ee_fraig_sat(lit);
		s32 assume[2];

		assume[0] = side ? -a : a;
		assume[1] = side ? b : -b;

		if (left == 0)
			return EE_MITER_UNKNOWN;

		s32 result = ee_sat_solve_under(&fraig->solver, left < EE_FRAIG_PROOF ? left : EE_FRAIG_PROOF, assume, 2);

		if (result == 1)
		{
			*row = 0;

			for (u32 k = 0; k < fraig->bits; k++)
				*row |= (u64)ee_sat_model(&fraig->solver, 2 + k) << k;

			return EE_MITER_DIFFER;
		}

		if (result != 0)
			return EE_MITER_UNKNOWN;
	}

	return EE_MITER_EQUAL;
}

static u32 ee_fraig_and(Fraig* fraig, u32 a, u32 b)
{
	if (a > b)
	{
		u32 swap = a;

		a = b;
		b = swap;
	}

	if (a == 0 || a == (b ^ 1u))
		return 0;

	if (a == 1 || a == b)
		return b;

	u64 key  = ee_hash(ee_hash(0x51ED270B27E1F2C3ull, a), b);
	u32 slot = (u32)key & (EE_FRAIG_SLOTS - 1);

	for (; fraig->strash[slot][2] != 0; slot = (slot + 1) & (EE_FRAIG_SLOTS - 1))
		if (fraig->strash[slot][0] == a && fraig->strash[slot][1] == b)
			return fraig->strash[slot][2] - 1;

	u32 id = fraig->count++;

	assert(id < EE_FRAIG_NODES);

	fraig->fan[id][0] = a;
	fraig->fan[id][1] = b;
	fraig->rep[id]    = 0;

	ee_fraig_eval(fraig, id, 0, EE_FRAIG_WORDS);
	ee_sat_reserve(&fraig->solver, id + 1);

	s32 g        = ee_fraig_sat(2 * id);
	s32 left[2]  = { -g, ee_fraig_sat(a) };
	s32 right[2] = { -g, ee_fraig_sat(b) };
	s32 both[3]  = { g, -ee_fraig_sat(a), -ee_fraig_sat(b) };

	ee_sat_add(&fraig->solver, left, 2);
	ee_sat_add(&fraig->solver, right, 2);
	ee_sat_add(&fraig->solver, both, 3);

	u32 result = 2 * id;

	for (u32 tries = 0; tries < EE_FRAIG_TRIES; tries++)
	{
		u32 other = ee_fraig_find(fraig, id);

		if (other == EE_SAT_NONE)
		{
			fraig->rep[id] = 1;

			ee_fraig_insert(fraig, id);
			break;
		}

		u32 lit    = 2 * other + (ee_fraig_turn(fraig, id) ^ ee_fraig_turn(fraig, other));
		u64 row    = 0;
		s32 status = ee_fraig_prove(fraig, id, lit, &row);

		if (status == EE_MITER_EQUAL)
		{
			s32 same[2] = { -g, ee_fraig_sat(lit) };
			s32 back[2] = { g, -ee_fraig_sat(lit) };

			ee_sat_add(&fraig->solver, same, 2);
			ee_sat_add(&fraig->solver, back, 2);

			fraig->proved += 1;
			result         = lit;
			break;
		}

		if (status != EE_MITER_DIFFER || !ee_fraig_learn(fraig, row))
			break;

		fraig->refuted += 1;
	}

	fraig->strash[slot][0] = a;
	fraig->strash[slot][1] = b;
	fraig->strash[slot][2] = result + 1;

	return result;
}

static u32 ee_fraig_ref(const Netlist* net, const u32* map, Ref ref)
{
	u32 lit;

	if (ref.id == EE_REF_ZERO)
		lit = 0;
	else if (ref.id < net->input_count)
		lit = 2 * (1 + ee_module_port_offset(net->input_widths, ref.id) + ref.offset);
	else
		lit = map[ref.id - net->input_count];

	assert(ref.id == EE_REF_ZERO || ref.id < net->input_count || (ref.port == 0 && ref.offset == 0));

	return lit ^ ref.inverted;
}

static void ee_fraig_build(Fraig* fraig, const Netlist* net, u32* map)
{
	for (u32 i = 0; i < net->node_count; i++)
	{
		const NetNode* node = &net->nodes[i];

		assert(node->function == EE_GATE && node->arity == 2);

		map[i] = ee_fraig_and(fraig, ee_fraig_ref(net, map, node->inputs[0]), ee_fraig_ref(net, map, node->inputs[1]));
	}
}

static void ee_fraig_open(Fraig* fraig, u32 bits, u64 budget)
{
	u64 rng = 0x2545F4914F6CDD1Dull;

	memset(fraig->sim, 0, sizeof(fraig->sim));
	memset(fraig->strash, 0, sizeof(fraig->strash));
	memset(fraig->classes, 0, sizeof(fraig->classes));

	fraig->bits    = bits;
	fraig->count   = 1 + bits;
	fraig->cex     = 0;
	fraig->budget  = budget;
	fraig->proved  = 0;
	fraig->refuted = 0;

	for (u32 k = 0; k < bits; k++)
		for (u32 w = 0; w < EE_FRAIG_RANDOM; w++)
			fraig->sim[1 + k][w] = ee_rand_u64(&rng);

	ee_sat_init(&fraig->solver, 1 + bits);

	s32 zero = -1;

	ee_sat_add(&fraig->solver, &zero, 1);

	for (u32 id = 0; id <= bits; id++)
	{
		fraig->rep[id] = 1;

		ee_fraig_insert(fraig, id);
	}
}

static u64 ee_net_row(const Netlist* net, const Library* library, u64 row)
{
	u64        columns[EE_SAMPLE_MAX_BITS];
	const u64* in[EE_SAMPLE_MAX_BITS];
	u64        values[EE_NET_MAX_OUTPUT_BITS];
	u64*       out[EE_NET_MAX_OUTPUT_BITS];
	u32        bits   = ee_net_input_bits(net);
	u64        result = 0;

	assert(bits <= EE_SAMPLE_MAX_BITS);

	for (u32 k = 0; k < bits; k++)
	{
		columns[k] = ((row >> k) & 1) ? ~0ull : 0;
		in[k]      = &columns[k];
	}

	for (u32 j = 0; j < net->output_count; j++)
		out[j] = &values[j];

	ee_net_eval(net, library, in, 1, out);

	for (u32 j = 0; j < net->output_count; j++)
		result |= (values[j] & 1) << j;

	return result;
}

static bool ee_fraig_probe(const Fraig* fraig, const Netlist* candidate, const Netlist* reference, const Library* library, u64* row)
{
	const u64* in[EE_SAMPLE_MAX_BITS];
	u64*       c_out[EE_NET_MAX_OUTPUT_BITS];
	u64*       s_out[EE_NET_MAX_OUTPUT_BITS];
	u32        outputs = reference->output_count;
	u64*       values  = (u64*)malloc((size_t)2 * outputs * EE_FRAIG_RANDOM * sizeof(u64));
	bool       differ  = false;

	assert(values != NULL && fraig->bits <= EE_SAMPLE_MAX_BITS);

	for (u32 k = 0; k < fraig->bits; k++)
		in[k] = fraig->sim[1 + k];

	for (u32 j = 0; j < outputs; j++)
	{
		c_out[j] = values + (size_t)j * EE_FRAIG_RANDOM;
		s_out[j] = values + (size_t)(outputs + j) * EE_FRAIG_RANDOM;
	}

	ee_net_eval(candidate, library, in, EE_FRAIG_RANDOM, c_out);
	ee_net_eval(reference, library, in, EE_FRAIG_RANDOM, s_out);

	for (u32 j = 0; j < outputs && !differ; j++)
	{
		for (u32 w = 0; w < EE_FRAIG_RANDOM && !differ; w++)
		{
			u64 mask = c_out[j][w] ^ s_out[j][w];
			u32 bit  = 0;

			if (mask == 0)
				continue;

			while (((mask >> bit) & 1ull) == 0)
				bit++;

			*row   = ee_fraig_row(fraig, w, bit);
			differ = true;
		}
	}

	free(values);

	return differ;
}

static Task ee_table_full;
static bool ee_table_ready;

static void ee_table_keep(const Task* task)
{
	size_t in_size  = (size_t)task->input_bits * task->words * sizeof(u64);
	size_t out_size = (size_t)task->output_bits * task->words * sizeof(u64);

	if (ee_table_ready)
	{
		free(ee_table_full.inputs);
		free(ee_table_full.targets);
	}

	ee_table_full         = *task;
	ee_table_full.inputs  = (u64*)malloc(in_size);
	ee_table_full.targets = (u64*)malloc(out_size);

	assert(ee_table_full.inputs != NULL && ee_table_full.targets != NULL);
	assert(task->rows == 1u << task->input_bits);

	memcpy(ee_table_full.inputs, task->inputs, in_size);
	memcpy(ee_table_full.targets, task->targets, out_size);

	ee_table_ready = true;
}

static s32 ee_table_check(const Netlist* candidate, const Library* library, u64* counterexample)
{
	const Task* full  = &ee_table_full;
	u32         words = full->words;
	const u64*  in[EE_SAMPLE_MAX_BITS];
	u64*        out[EE_NET_MAX_OUTPUT_BITS];
	u64*        space = (u64*)malloc((size_t)full->output_bits * words * sizeof(u64));

	assert(ee_table_ready && space != NULL && candidate->output_count == full->output_bits);

	for (u32 k = 0; k < full->input_bits; k++)
		in[k] = full->inputs + (size_t)k * words;

	for (u32 j = 0; j < full->output_bits; j++)
		out[j] = space + (size_t)j * words;

	ee_net_eval(candidate, library, in, words, out);

	s32 status = EE_MITER_EQUAL;

	for (u32 w = 0; w < words && status == EE_MITER_EQUAL; w++)
	{
		u64 diff = 0;

		for (u32 j = 0; j < full->output_bits; j++)
			diff |= out[j][w] ^ full->targets[(size_t)j * words + w];

		diff &= w + 1 == words ? full->last_mask : ~0ull;

		if (diff != 0)
		{
			unsigned long bit = 0;

			_BitScanForward64(&bit, diff);

			*counterexample = (u64)w * 64 + bit;
			status          = EE_MITER_DIFFER;
		}
	}

	free(space);

	return status;
}

#ifndef EE_TABLE_BATCH
#define EE_TABLE_BATCH (64)
#endif

static u32 ee_table_wrong(const Netlist* candidate, const Library* library, u64* rows, u32 limit)
{
	const Task* full  = &ee_table_full;
	u32         words = full->words;
	const u64*  in[EE_SAMPLE_MAX_BITS];
	u64*        out[EE_NET_MAX_OUTPUT_BITS];
	u64*        space = (u64*)malloc((size_t)full->output_bits * words * sizeof(u64));
	u64*        diff  = (u64*)malloc((size_t)words * sizeof(u64));

	assert(ee_table_ready && space != NULL && diff != NULL && candidate->output_count == full->output_bits);

	for (u32 k = 0; k < full->input_bits; k++)
		in[k] = full->inputs + (size_t)k * words;

	for (u32 j = 0; j < full->output_bits; j++)
		out[j] = space + (size_t)j * words;

	ee_net_eval(candidate, library, in, words, out);

	u64 total = 0;

	for (u32 w = 0; w < words; w++)
	{
		diff[w] = 0;

		for (u32 j = 0; j < full->output_bits; j++)
			diff[w] |= out[j][w] ^ full->targets[(size_t)j * words + w];

		diff[w] &= w + 1 == words ? full->last_mask : ~0ull;
		total   += ee_popcount_u64(diff[w]);
	}

	u32 count = 0;
	u64 seen  = 0;

	for (u32 w = 0; w < words && count < limit; w++)
	{
		for (u64 bits = diff[w]; bits != 0 && count < limit; bits &= bits - 1)
		{
			unsigned long bit = 0;

			_BitScanForward64(&bit, bits);

			if (seen * limit >= (u64)count * total)
				rows[count++] = (u64)w * 64 + bit;

			seen += 1;
		}
	}

	free(space);
	free(diff);

	return count;
}

static s32 ee_miter(const Netlist* candidate, const Netlist* reference, const Library* library, u64 budget, u64* counterexample)
{
	if (reference == NULL)
		return ee_table_check(candidate, library, counterexample);

	Netlist* flat = (Netlist*)malloc(sizeof(Netlist));
	u32      bits = ee_net_input_bits(reference);

	assert(flat != NULL);
	assert(ee_net_flat(reference));
	assert(ee_net_input_bits(candidate) == bits && bits <= EE_SAMPLE_MAX_BITS);
	assert(candidate->output_count == reference->output_count);

	bool ok = true;

	if (ee_net_flat(candidate))
		*flat = *candidate;
	else
		ok = ee_net_inline(flat, candidate, library, -1);

	if (!ok)
	{
		free(flat);

		return EE_MITER_UNKNOWN;
	}

	Fraig* fraig   = (Fraig*)malloc(sizeof(Fraig));
	u32*   c_map   = (u32*)malloc((size_t)(flat->node_count + 1) * sizeof(u32));
	u32*   s_map   = (u32*)malloc((size_t)(reference->node_count + 1) * sizeof(u32));
	u32    outputs = reference->output_count;
	u32    c_out[EE_NET_MAX_OUTPUT_BITS];
	u32    s_out[EE_NET_MAX_OUTPUT_BITS];
	s32    any[EE_NET_MAX_OUTPUT_BITS];
	u32    opened  = 0;
	s32    result  = 0;
	u64    row     = 0;

	assert(fraig != NULL && c_map != NULL && s_map != NULL);

	ee_fraig_open(fraig, bits, budget / 2);

	result = ee_fraig_probe(fraig, flat, reference, library, &row) ? 1 : 0;

	if (result == 0)
	{
		ee_fraig_build(fraig, flat, c_map);
		ee_fraig_build(fraig, reference, s_map);
	}

	for (u32 j = 0; j < outputs && result == 0; j++)
	{
		c_out[j] = ee_fraig_ref(flat, c_map, flat->outputs[j]);
		s_out[j] = ee_fraig_ref(reference, s_map, reference->outputs[j]);
	}

	for (u32 j = 0; j < outputs && result == 0; j++)
	{
		for (u32 w = 0; w < EE_FRAIG_WORDS && result == 0; w++)
		{
			u64 differ = ee_fraig_word(fraig, c_out[j], w) ^ ee_fraig_word(fraig, s_out[j], w);

			if (differ == 0)
				continue;

			u32 bit = 0;

			while (((differ >> bit) & 1ull) == 0)
				bit++;

			row    = ee_fraig_row(fraig, w, bit);
			result = 1;
		}
	}

	for (u32 j = 0; j < outputs && result == 0; j++)
	{
		if (c_out[j] == s_out[j])
			continue;

		s32 d    = (s32)(fraig->count + 1 + opened);
		s32 c    = ee_fraig_sat(c_out[j]);
		s32 s    = ee_fraig_sat(s_out[j]);
		s32 x[3] = { -d, c, s };
		s32 y[3] = { -d, -c, -s };
		s32 z[3] = { d, -c, s };
		s32 w[3] = { d, c, -s };

		ee_sat_reserve(&fraig->solver, (u32)d);
		ee_sat_add(&fraig->solver, x, 3);
		ee_sat_add(&fraig->solver, y, 3);
		ee_sat_add(&fraig->solver, z, 3);
		ee_sat_add(&fraig->solver, w, 3);

		any[opened++] = d;
	}

	if (result == 0 && opened > 0)
	{
		u64 left = fraig->solver.conflicts < budget ? budget - fraig->solver.conflicts : 0;

		ee_sat_add(&fraig->solver, any, opened);

		result = left > 0 ? ee_sat_solve(&fraig->solver, left) : -1;

		for (u32 k = 0; k < bits && result == 1; k++)
			row |= (u64)ee_sat_model(&fraig->solver, 2 + k) << k;
	}

	if (result == 1)
	{
		*counterexample = row;

		assert(ee_net_row(flat, library, row) != ee_net_row(reference, library, row));
	}

	ee_sat_free(&fraig->solver);
	free(fraig);
	free(c_map);
	free(s_map);
	free(flat);

	return result == 1 ? EE_MITER_DIFFER : result == 0 ? EE_MITER_EQUAL : EE_MITER_UNKNOWN;
}

static u64 ee_cegis_ref_key(Ref ref)
{
	return (u64)ref.id | (u64)ref.port << 16 | (u64)ref.offset << 24 | (u64)ref.inverted << 32;
}

static u64 ee_net_key(const Netlist* net)
{
	u64 key = 0xCBF29CE484222325ull;

	key = ee_hash(key, net->input_count | (u64)net->node_count << 16 | (u64)net->output_count << 40);

	for (u32 i = 0; i < net->node_count; i++)
	{
		key = ee_hash(key, net->nodes[i].function | (u64)net->nodes[i].arity << 8);

		for (u32 k = 0; k < net->nodes[i].arity; k++)
			key = ee_hash(key, ee_cegis_ref_key(net->nodes[i].inputs[k]));
	}

	for (u32 j = 0; j < net->output_count; j++)
		key = ee_hash(key, ee_cegis_ref_key(net->outputs[j]));

	return key != 0 ? key : 1;
}

typedef struct ProofCache
{
	u64 keys[EE_PROOF_SLOTS];
	s32 status[EE_PROOF_SLOTS];
	u64 rows[EE_PROOF_SLOTS];
	u32 count;
} ProofCache;

static s32 ee_proof_find(const ProofCache* cache, u64 key, u64* row)
{
	for (u32 probe = 0, slot = (u32)(key % EE_PROOF_SLOTS); probe < EE_PROOF_SLOTS && cache->keys[slot] != 0; probe++, slot = (slot + 1) % EE_PROOF_SLOTS)
	{
		if (cache->keys[slot] != key)
			continue;

		*row = cache->rows[slot];

		return cache->status[slot];
	}

	return EE_MITER_MISSING;
}

static void ee_proof_store(ProofCache* cache, u64 key, s32 status, u64 row)
{
	if (cache->count * 2 >= EE_PROOF_SLOTS)
		memset(cache, 0, sizeof(*cache));

	u32 slot = (u32)(key % EE_PROOF_SLOTS);

	while (cache->keys[slot] != 0 && cache->keys[slot] != key)
		slot = (slot + 1) % EE_PROOF_SLOTS;

	cache->count       += cache->keys[slot] == 0;
	cache->keys[slot]   = key;
	cache->status[slot] = status;
	cache->rows[slot]   = row;
}

typedef struct Sample
{
	Task*          task;
	const Netlist* reference;
	const Library* library;
	u32            bits;
	u32            start;
	u32            limit;
	u32            count;
	u32            capacity;
	u64*           rows;
	u8*            kinds;
	u64            rng;
	u32            pending_count;
	u64            pending[EE_SAMPLE_PENDING];
	u32            found;
} Sample;

static u64 ee_sample_random(Sample* sample)
{
	u64 row = ee_rand_u64(&sample->rng);

	return sample->bits >= 64 ? row : row & ((1ull << sample->bits) - 1);
}

static void ee_sample_push(Sample* sample, u64 row, u8 kind)
{
	assert(sample->bits >= 64 || row >> sample->bits == 0);

	for (u32 r = 0; kind != EE_SAMPLE_RANDOM && r < sample->count; r++)
	{
		if (sample->rows[r] != row)
			continue;

		sample->kinds[r] = sample->kinds[r] > kind ? sample->kinds[r] : kind;

		return;
	}

	if (sample->count == sample->capacity)
	{
		sample->capacity = sample->capacity < 1024 ? 1024 : sample->capacity * 2;
		sample->rows     = (u64*)realloc(sample->rows, sample->capacity * sizeof(u64));
		sample->kinds    = (u8*)realloc(sample->kinds, sample->capacity * sizeof(u8));

		assert(sample->rows != NULL && sample->kinds != NULL);
	}

	sample->rows[sample->count]  = row;
	sample->kinds[sample->count] = kind;
	sample->count               += 1;
}

static void ee_sample_structured(Sample* sample)
{
	const Task* task  = sample->task;
	u64         all   = sample->bits >= 64 ? ~0ull : (1ull << sample->bits) - 1;
	u64         carry = 0;

	ee_sample_push(sample, 0, EE_SAMPLE_PINNED);
	ee_sample_push(sample, all, EE_SAMPLE_PINNED);

	for (u32 k = 0; k < sample->bits; k++)
	{
		ee_sample_push(sample, 1ull << k, EE_SAMPLE_PINNED);
		ee_sample_push(sample, all ^ (1ull << k), EE_SAMPLE_PINNED);
	}

	for (u32 p = 0; p < task->input_count; p++)
		if (task->input_widths[p] == 1)
			carry |= 1ull << ee_module_port_offset(task->input_widths, p);

	for (u32 p = 0; p < task->input_count; p++)
	{
		for (u32 q = 0; q < task->input_count; q++)
		{
			if (p == q || task->input_widths[p] < 2 || task->input_widths[q] < 2)
				continue;

			u32 low  = ee_module_port_offset(task->input_widths, p);
			u32 high = ee_module_port_offset(task->input_widths, q);

			for (u32 k = 1; k <= task->input_widths[p]; k++)
			{
				u64 row = (((1ull << k) - 1) << low) | (1ull << high);

				ee_sample_push(sample, row, EE_SAMPLE_PINNED);
				ee_sample_push(sample, row | carry, EE_SAMPLE_PINNED);
			}
		}
	}
}

static void ee_sample_evict(Sample* sample, u8 kind, u32 remove)
{
	u32* order = (u32*)malloc((size_t)sample->count * sizeof(u32));
	u32  found = 0;

	assert(order != NULL);

	for (u32 r = 0; r < sample->count; r++)
		if (sample->kinds[r] == kind)
			order[found++] = r;

	remove = remove < found ? remove : found;

	for (u32 i = 0; i < remove; i++)
	{
		u32 j    = i + ee_rand_below(&sample->rng, found - i);
		u32 swap = order[i];

		order[i] = order[j];
		order[j] = swap;

		sample->kinds[order[i]] = 0xFF;
	}

	u32 kept = 0;

	for (u32 r = 0; r < sample->count; r++)
	{
		if (sample->kinds[r] == 0xFF)
			continue;

		sample->rows[kept]  = sample->rows[r];
		sample->kinds[kept] = sample->kinds[r];
		kept               += 1;
	}

	sample->count = kept;

	free(order);
}

static void ee_sample_fit(Sample* sample)
{
	for (u8 kind = EE_SAMPLE_RANDOM; kind < EE_SAMPLE_PINNED && sample->count > sample->limit; kind++)
		ee_sample_evict(sample, kind, sample->count - sample->limit);

	while (sample->count % 64 != 0)
		ee_sample_push(sample, ee_sample_random(sample), EE_SAMPLE_RANDOM);

	assert(sample->count / 64 <= EE_MAX_WORDS);
}

static void ee_sample_targets(const Netlist* reference, const Library* library, Task* task)
{
	const u64* in[EE_SAMPLE_MAX_BITS];
	u64*       out[EE_NET_MAX_OUTPUT_BITS];

	if (reference == NULL)
	{
		const Task* full = &ee_table_full;

		assert(ee_table_ready);

		memset(task->targets, 0, (size_t)task->output_bits * task->words * sizeof(u64));

		for (u32 r = 0; r < task->rows; r++)
		{
			u64 row = 0;

			for (u32 k = 0; k < task->input_bits; k++)
				row |= ((task->inputs[(size_t)k * task->words + (r >> 6)] >> (r & 63)) & 1ull) << k;

			for (u32 j = 0; j < task->output_bits; j++)
				task->targets[(size_t)j * task->words + (r >> 6)] |= ((full->targets[(size_t)j * full->words + (row >> 6)] >> (row & 63)) & 1ull) << (r & 63);
		}

		return;
	}

	assert(ee_net_input_bits(reference) == task->input_bits);
	assert(reference->output_count == task->output_bits);

	for (u32 k = 0; k < task->input_bits; k++)
		in[k] = task->inputs + (size_t)k * task->words;

	for (u32 j = 0; j < task->output_bits; j++)
		out[j] = task->targets + (size_t)j * task->words;

	ee_net_eval(reference, library, in, task->words, out);
}

static void ee_sample_build(Sample* sample)
{
	ee_sample_fit(sample);
	ee_task_rows(sample->task, sample->rows, sample->count);
	ee_sample_targets(sample->reference, sample->library, sample->task);
}

static void ee_sample_open(Sample* sample, Task* task, const Netlist* reference, const Library* library, u32 start, u32 limit, u64 seed)
{
	assert((reference != NULL && ee_net_flat(reference)) || ee_table_ready);
	assert(start > 0 && start <= limit);

	if (reference != NULL && task->inputs != NULL && task->input_bits <= EE_TASK_MAX_BITS && task->rows == 1u << task->input_bits)
		assert(ee_net_correct(reference, library, task));

	free(sample->rows);
	free(sample->kinds);

	memset(sample, 0, sizeof(*sample));

	sample->task      = task;
	sample->reference = reference;
	sample->library   = library;
	sample->bits      = task->input_bits;
	sample->start     = start;
	sample->limit     = limit;
	sample->rng       = seed != 0 ? seed : 1;

	ee_sample_structured(sample);

	while (sample->count < start)
		ee_sample_push(sample, ee_sample_random(sample), EE_SAMPLE_RANDOM);

	ee_sample_build(sample);
}

static void ee_sample_note(Sample* sample, u64 row)
{
	for (u32 i = 0; i < sample->pending_count; i++)
		if (sample->pending[i] == row)
			return;

	if (sample->pending_count < EE_SAMPLE_PENDING)
		sample->pending[sample->pending_count++] = row;
}

static u32 ee_sample_commit(Sample* sample)
{
	u32 count = sample->pending_count;

	if (count == 0)
		return 0;

	for (u32 i = 0; i < count; i++)
	{
		u64 row = sample->pending[i];

		ee_sample_push(sample, row, EE_SAMPLE_PINNED);

		for (u32 k = 0; k < sample->bits; k++)
			ee_sample_push(sample, row ^ (1ull << k), EE_SAMPLE_NEIGHBOUR);
	}

	sample->found         += count;
	sample->pending_count  = 0;

	ee_sample_build(sample);

	return count;
}

static f64 ee_sample_holdout(Sample* sample, const Netlist* net, u32 count)
{
	Task probe = *sample->task;
	u64* rows  = (u64*)malloc((size_t)count * sizeof(u64));

	assert(rows != NULL && count % 64 == 0);

	for (u32 r = 0; r < count; r++)
		rows[r] = ee_sample_random(sample);

	probe.inputs  = NULL;
	probe.targets = NULL;

	ee_task_rows(&probe, rows, count);
	ee_sample_targets(sample->reference, sample->library, &probe);

	u32 total = probe.output_bits * probe.rows;
	u32 score = ee_net_score(net, sample->library, &probe);

	ee_task_free(&probe);
	free(rows);

	return (f64)(total - score) / total;
}

static void ee_sample_close(Sample* sample)
{
	free(sample->rows);
	free(sample->kinds);

	memset(sample, 0, sizeof(*sample));
}

#endif
