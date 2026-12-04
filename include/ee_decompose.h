#ifndef EE_DECOMPOSE_H
#define EE_DECOMPOSE_H

#include "stdio.h"
#include "ee_nodes.h"
#include "ee_netlist.h"
#include "ee_library.h"
#include "ee_evolve.h"
#include "ee_local.h"

#ifndef EE_DECOMPOSE
#define EE_DECOMPOSE            (1)
#endif
#ifndef EE_DECOMPOSE_B0
#define EE_DECOMPOSE_B0         (1000000)
#endif
#ifndef EE_DECOMPOSE_BMIN
#define EE_DECOMPOSE_BMIN       (100000)
#endif
#define EE_DECOMPOSE_EXACT      (5)
#define EE_DECOMPOSE_MAX_GATES  (16)
#define EE_DECOMPOSE_SAT_BUDGET (1000000)
#define EE_DECOMPOSE_HASH       (4096)

enum
{
	EE_GROUP_TRIVIAL,
	EE_GROUP_EXACT,
	EE_GROUP_EVOLVE
};

typedef struct DecomposeGroup
{
	u32      support;
	u32      size;
	u32      count;
	u32      outputs[EE_NET_MAX_OUTPUT_BITS];
	u32      inputs[EE_TASK_MAX_BITS];
	u32      kind;
	bool     done;
	bool     solved;
	u32      wrong;
	u32      cost;
	u64      budget;
	Netlist* net;
} DecomposeGroup;

typedef struct Decomposition
{
	u32            inputs;
	u32            outputs;
	u32            supports[EE_NET_MAX_OUTPUT_BITS];
	u32            group_count;
	DecomposeGroup groups[EE_NET_MAX_OUTPUT_BITS];
	u32            largest;
	u32            small;
	bool           useful;
} Decomposition;

static u32 ee_task_bit(const Task* task, u32 output, u32 row)
{
	return (u32)((task->targets[(size_t)output * task->words + (row >> 6)] >> (row & 63)) & 1u);
}

static bool ee_task_full(const Task* task)
{
	return task->inputs != NULL && task->input_bits <= EE_TASK_MAX_BITS && task->rows == 1u << task->input_bits;
}

static u32 ee_decompose_support(const Task* task, u32 output)
{
	u32 support = 0;

	for (u32 i = 0; i < task->input_bits; i++)
	{
		u32 flip = 1u << i;

		for (u32 row = 0; row < task->rows; row++)
		{
			if ((row & flip) != 0 || ee_task_bit(task, output, row) == ee_task_bit(task, output, row | flip))
				continue;

			support |= flip;
			break;
		}
	}

	return support;
}

static u64 ee_decompose_budget(u32 size, u32 inputs)
{
	u64 budget = ((u64)EE_DECOMPOSE_B0 << size) >> inputs;

	return budget < EE_DECOMPOSE_BMIN ? EE_DECOMPOSE_BMIN : budget;
}

static void ee_decompose_plan(Decomposition* dec, const Task* task)
{
	assert(ee_task_full(task));
	assert(task->output_bits <= EE_NET_MAX_OUTPUT_BITS);

	memset(dec, 0, sizeof(*dec));

	dec->inputs  = task->input_bits;
	dec->outputs = task->output_bits;

	for (u32 j = 0; j < task->output_bits; j++)
	{
		u32 support = ee_decompose_support(task, j);
		s32 found   = -1;

		dec->supports[j] = support;

		for (u32 g = 0; g < dec->group_count && found < 0; g++)
			if (dec->groups[g].support == support)
				found = (s32)g;

		if (found < 0)
		{
			DecomposeGroup* group = &dec->groups[dec->group_count];

			found          = (s32)dec->group_count++;
			group->support = support;
			group->size    = ee_popcount_u64(support);

			for (u32 i = 0, k = 0; i < task->input_bits; i++)
				if ((support >> i) & 1u)
					group->inputs[k++] = i;

			group->kind   = group->size <= 1 ? EE_GROUP_TRIVIAL : group->size <= EE_DECOMPOSE_EXACT ? EE_GROUP_EXACT : EE_GROUP_EVOLVE;
			group->budget = ee_decompose_budget(group->size, task->input_bits);
		}

		DecomposeGroup* group = &dec->groups[found];

		group->outputs[group->count++] = j;
	}

	for (u32 i = 1; i < dec->group_count; i++)
	{
		DecomposeGroup item = dec->groups[i];
		u32            j    = i;

		while (j > 0 && dec->groups[j - 1].size > item.size)
		{
			dec->groups[j] = dec->groups[j - 1];
			j--;
		}

		dec->groups[j] = item;
	}

	for (u32 g = 0; g < dec->group_count; g++)
	{
		const DecomposeGroup* group = &dec->groups[g];

		dec->largest  = group->size > dec->largest ? group->size : dec->largest;
		dec->small   += group->kind != EE_GROUP_EVOLVE ? group->count : 0;
	}

	dec->useful = (dec->group_count > 1 && dec->largest < dec->inputs) || (dec->small > 0 && (dec->group_count > 1 || dec->largest < dec->inputs));
}

static void ee_decompose_print_set(u32 support, u32 inputs)
{
	printf("{");

	for (u32 i = 0, first = 1; i < inputs; i++)
	{
		if (!((support >> i) & 1u))
			continue;

		printf("%s%u", first ? "" : " ", i);
		first = 0;
	}

	printf("}");
}

static void ee_decompose_print(const Decomposition* dec, const char* name)
{
	static const char* kinds[] = { "trivial", "exact SAT", "evolution" };

	printf("%s: decomposition analysis, %u inputs, %u outputs\n", name, dec->inputs, dec->outputs);

	for (u32 j = 0; j < dec->outputs; j++)
	{
		printf("  output %2u: |S| = %2u ", j, ee_popcount_u64(dec->supports[j]));
		ee_decompose_print_set(dec->supports[j], dec->inputs);
		printf("\n");
	}

	for (u32 g = 0; g < dec->group_count; g++)
	{
		const DecomposeGroup* group = &dec->groups[g];

		printf("  group %2u: %2u outputs, |S| = %2u, %-9s, budget %llu, outputs", g, group->count, group->size, kinds[group->kind], (unsigned long long)group->budget);

		for (u32 h = 0; h < group->count; h++)
			printf(" %u", group->outputs[h]);

		printf("\n");
	}

	printf("  largest group table 2^%u = %u rows of 2^%u = %u, reduction %ux\n", dec->largest, 1u << dec->largest, dec->inputs, 1u << dec->inputs, 1u << (dec->inputs - dec->largest));
	printf("  %u groups, %u outputs solved without evolution: %s\n", dec->group_count, dec->small, dec->useful ? "decomposition useful" : "decomposition not useful");
}

static Task ee_decompose_task(const Task* task, const DecomposeGroup* group)
{
	u8   width      = (u8)(group->size > 0 ? group->size : 1);
	u8   outputs[2] = { (u8)(group->count > EE_MAX_WIDTH ? EE_MAX_WIDTH : group->count), (u8)(group->count > EE_MAX_WIDTH ? group->count - EE_MAX_WIDTH : 0) };
	u32  ports      = group->count > EE_MAX_WIDTH ? 2 : 1;
	Task sub        = ee_task_alloc(1, &width, ports, outputs);

	assert(ee_task_full(task));
	assert(sub.output_bits == group->count);

	for (u32 r = 0; r < sub.rows; r++)
	{
		u32 row = 0;

		for (u32 k = 0; k < group->size; k++)
			row |= ((r >> k) & 1u) << group->inputs[k];

		for (u32 h = 0; h < group->count; h++)
			sub.targets[(size_t)h * sub.words + (r >> 6)] |= (u64)ee_task_bit(task, group->outputs[h], row) << (r & 63);
	}

	return sub;
}

static void ee_decompose_shape(Netlist* net, const Task* sub)
{
	ee_net_init(net, sub->input_count, sub->input_widths, sub->output_port_count, sub->output_widths);
}

static void ee_decompose_trivial(DecomposeGroup* group, const Task* sub)
{
	Netlist* net = group->net;

	assert(group->kind == EE_GROUP_TRIVIAL && net != NULL);

	ee_decompose_shape(net, sub);

	for (u32 h = 0; h < group->count; h++)
	{
		u32 low  = ee_task_bit(sub, h, 0);
		u32 high = ee_task_bit(sub, h, 1);

		assert(group->size == 1 || low == high);

		net->outputs[h] = low == high ? ee_ref_flip(ee_ref(EE_REF_ZERO, 0, 0), low) : ee_ref_flip(ee_ref(0, 0, 0), low);
	}

	group->solved = true;
}

static Ref ee_decompose_signal(u32 signal, u32 m, u32 inverted)
{
	return ee_ref_flip(signal < m ? ee_ref(0, 0, signal) : ee_ref(1 + signal - m, 0, 0), inverted);
}

static bool ee_decompose_exact(DecomposeGroup* group, const Task* sub, const Library* library)
{
	u32 m = group->size;
	u32 gates[4 * EE_DECOMPOSE_MAX_GATES];
	u32 outs[2 * EE_NET_MAX_OUTPUT_BITS];

	(void)library;

	assert(group->kind == EE_GROUP_EXACT && m >= 2 && sub->words == 1);

	for (u32 k = 1; k <= EE_DECOMPOSE_MAX_GATES; k++)
	{
		s32 result = ee_local_synth(sub->inputs, m, sub->rows, sub->targets, group->count, k, EE_DECOMPOSE_SAT_BUDGET, gates, outs);

		if (result != 1)
			continue;

		Netlist* net = group->net;

		ee_decompose_shape(net, sub);

		for (u32 i = 0; i < k; i++)
		{
			Ref a = ee_decompose_signal(gates[4 * i], m, gates[4 * i + 2]);
			Ref b = ee_decompose_signal(gates[4 * i + 1], m, gates[4 * i + 3]);

			ee_gate_and(net, a, b);
		}

		for (u32 h = 0; h < group->count; h++)
			net->outputs[h] = ee_decompose_signal(outs[2 * h], m, outs[2 * h + 1]);

		ee_net_compact(net);

		assert(ee_net_correct(net, library, sub));

		group->solved = true;

		return true;
	}

	return false;
}

typedef struct Strash
{
	u64 keys[EE_DECOMPOSE_HASH];
	u32 nodes[EE_DECOMPOSE_HASH];
	u8  used[EE_DECOMPOSE_HASH];
} Strash;

static u32 ee_strash_literal(Ref ref)
{
	assert(ref.port == 0);

	return (((u32)ref.id << 8 | ref.offset) << 1) | ref.inverted;
}

static bool ee_strash_and(Netlist* net, Strash* strash, Ref a, Ref b, Ref* out)
{
	Ref zero = ee_ref(EE_REF_ZERO, 0, 0);

	if (a.id == EE_REF_ZERO)
	{
		*out = a.inverted ? b : zero;
		return true;
	}

	if (b.id == EE_REF_ZERO)
	{
		*out = b.inverted ? a : zero;
		return true;
	}

	if (ee_ref_same(a, b))
	{
		*out = a.inverted == b.inverted ? a : zero;
		return true;
	}

	u32 la = ee_strash_literal(a);
	u32 lb = ee_strash_literal(b);

	if (la > lb)
	{
		Ref swap = a;
		u32 lit  = la;

		a  = b;
		b  = swap;
		la = lb;
		lb = lit;
	}

	u64 key  = (u64)la << 32 | lb;
	u32 slot = (u32)(ee_hash(0x51A5, key) & (EE_DECOMPOSE_HASH - 1));

	while (strash->used[slot] && strash->keys[slot] != key)
		slot = (slot + 1) & (EE_DECOMPOSE_HASH - 1);

	if (strash->used[slot])
	{
		*out = ee_ref(strash->nodes[slot], 0, 0);
		return true;
	}

	if (net->node_count >= EE_NET_CAPACITY)
		return false;

	*out = ee_gate_and(net, a, b);

	strash->used[slot]  = 1;
	strash->keys[slot]  = key;
	strash->nodes[slot] = out->id;

	return true;
}

static Ref ee_decompose_map(const Netlist* sub, const Ref* map, const Ref* bits, Ref ref)
{
	if (ref.id == EE_REF_ZERO)
		return ref;

	if (ref.id < sub->input_count)
		return ee_ref_flip(bits[ref.offset], ref.inverted);

	return ee_ref_flip(map[ref.id - sub->input_count], ref.inverted);
}

static bool ee_decompose_merge(Netlist* out, const Task* task, const Decomposition* dec, bool partial)
{
	static Strash strash;
	static Ref    map[EE_NET_CAPACITY];

	Ref global[EE_TASK_MAX_BITS];

	memset(&strash, 0, sizeof(strash));

	ee_net_init(out, task->input_count, task->input_widths, task->output_port_count, task->output_widths);

	for (u32 j = 0; j < out->output_count; j++)
		out->outputs[j] = ee_ref(EE_REF_ZERO, 0, 0);

	for (u32 i = 0, bit = 0; i < task->input_count; i++)
		for (u32 b = 0; b < task->input_widths[i]; b++)
			global[bit++] = ee_ref(i, 0, b);

	for (u32 g = 0; g < dec->group_count; g++)
	{
		const DecomposeGroup* group = &dec->groups[g];
		const Netlist*        sub   = group->net;
		Ref                   bits[EE_TASK_MAX_BITS] = { 0 };

		if ((sub == NULL || !group->done) && partial)
			continue;

		if (sub == NULL || !group->done)
			return false;

		assert(sub->input_count == 1 && sub->output_count == group->count);

		for (u32 k = 0; k < group->size; k++)
			bits[k] = global[group->inputs[k]];

		for (u32 i = 0; i < sub->node_count; i++)
		{
			const NetNode* node = &sub->nodes[i];

			assert(node->function == EE_GATE && node->arity == 2);

			Ref a = ee_decompose_map(sub, map, bits, node->inputs[0]);
			Ref b = ee_decompose_map(sub, map, bits, node->inputs[1]);

			if (!ee_strash_and(out, &strash, a, b, &map[i]))
				return false;
		}

		for (u32 h = 0; h < group->count; h++)
			out->outputs[group->outputs[h]] = ee_decompose_map(sub, map, bits, sub->outputs[h]);
	}

	ee_net_compact(out);

	return true;
}

static void ee_decompose_free(Decomposition* dec)
{
	for (u32 g = 0; g < dec->group_count; g++)
	{
		free(dec->groups[g].net);

		dec->groups[g].net = NULL;
	}
}

#ifndef EE_SHANNON_LEAF
#define EE_SHANNON_LEAF (4)
#endif

typedef struct Shannon
{
	const Task*    task;
	const Library* library;
	Netlist*       out;
	Strash*        strash;
	Ref            global[EE_TASK_MAX_BITS];
	u32            leaves;
	u32            splits;
} Shannon;

static u32 ee_shannon_support(const Task* task, u32 output, u32 fixed, u32 value)
{
	u32 support = 0;

	for (u32 i = 0; i < task->input_bits; i++)
	{
		u32 flip = 1u << i;

		if (fixed & flip)
			continue;

		for (u32 row = 0; row < task->rows; row++)
		{
			if ((row & flip) != 0 || (row & fixed) != value || ee_task_bit(task, output, row) == ee_task_bit(task, output, row | flip))
				continue;

			support |= flip;
			break;
		}
	}

	return support;
}

static bool ee_shannon_leaf_npn(Shannon* sh, u32 output, u32 value, u32 support, Ref* result)
{
	u32 inputs[4];
	u32 size  = 0;
	u32 truth = 0;

	if (!ee_rewrite_init())
		return false;

	for (u32 i = 0; i < sh->task->input_bits; i++)
		if ((support >> i) & 1u)
			inputs[size++] = i;

	for (u32 r = 0; r < 16; r++)
	{
		u32 row = value;

		for (u32 k = 0; k < size; k++)
			row |= ((r >> k) & 1u) << inputs[k];

		truth |= ee_task_bit(sh->task, output, row) << r;
	}

	RewriteClass entry = { 0 };
	u32          lits[4];
	Ref          signals[5 + EE_REWRITE_GATES];
	Ref          zero = ee_ref(EE_REF_ZERO, 0, 0);

	for (u32 j = 0; j < 4; j++)
		lits[j] = ee_local_lit(1 + j, 0);

	u32 out = ee_rewrite_emit(&entry, truth, lits);

	signals[0] = zero;

	for (u32 j = 0; j < 4; j++)
		signals[1 + j] = j < size ? sh->global[inputs[j]] : zero;

	for (u32 i = 0; i < entry.gates; i++)
	{
		Ref a = ee_ref_flip(signals[entry.fan[i][0] >> 1], entry.fan[i][0] & 1u);
		Ref b = ee_ref_flip(signals[entry.fan[i][1] >> 1], entry.fan[i][1] & 1u);

		if (!ee_strash_and(sh->out, sh->strash, a, b, &signals[5 + i]))
			return false;
	}

	*result     = ee_ref_flip(signals[out >> 1], out & 1u);
	sh->leaves += 1;

	return true;
}

static bool ee_shannon_leaf(Shannon* sh, u32 output, u32 value, u32 support, Ref* result)
{
	static Netlist net;

	DecomposeGroup group = { 0 };
	u32            size  = ee_popcount_u64(support);
	u8             width = (u8)size;
	u8             one   = 1;

	group.kind       = EE_GROUP_EXACT;
	group.size       = size;
	group.count      = 1;
	group.outputs[0] = output;
	group.net        = &net;

	for (u32 i = 0, k = 0; i < sh->task->input_bits; i++)
		if ((support >> i) & 1u)
			group.inputs[k++] = i;

	Task sub = ee_task_alloc(1, &width, 1, &one);

	for (u32 r = 0; r < sub.rows; r++)
	{
		u32 row = value;

		for (u32 k = 0; k < size; k++)
			row |= ((r >> k) & 1u) << group.inputs[k];

		sub.targets[r >> 6] |= (u64)ee_task_bit(sh->task, output, row) << (r & 63);
	}

	bool ok = ee_decompose_exact(&group, &sub, sh->library);

	ee_task_free(&sub);

	if (!ok)
		return false;

	Ref bits[EE_TASK_MAX_BITS];
	Ref map[EE_NET_CAPACITY];

	for (u32 k = 0; k < size; k++)
		bits[k] = sh->global[group.inputs[k]];

	for (u32 i = 0; i < net.node_count; i++)
	{
		Ref a = ee_decompose_map(&net, map, bits, net.nodes[i].inputs[0]);
		Ref b = ee_decompose_map(&net, map, bits, net.nodes[i].inputs[1]);

		if (!ee_strash_and(sh->out, sh->strash, a, b, &map[i]))
			return false;
	}

	*result     = ee_decompose_map(&net, map, bits, net.outputs[0]);
	sh->leaves += 1;

	return true;
}

static bool ee_shannon_node(Shannon* sh, u32 output, u32 fixed, u32 value, Ref* result)
{
	const Task* task    = sh->task;
	u32         support = ee_shannon_support(task, output, fixed, value);
	u32         size    = ee_popcount_u64(support);
	Ref         zero    = ee_ref(EE_REF_ZERO, 0, 0);

	if (size == 0)
	{
		*result = ee_ref_flip(zero, ee_task_bit(task, output, value));
		return true;
	}

	if (size == 1)
	{
		unsigned long i = 0;

		_BitScanForward(&i, support);

		*result = ee_ref_flip(sh->global[i], ee_task_bit(task, output, value) != 0);
		return true;
	}

	if (size <= 4 && ee_shannon_leaf_npn(sh, output, value, support, result))
		return true;

	if (size <= EE_SHANNON_LEAF && ee_shannon_leaf(sh, output, value, support, result))
		return true;

	u32 split = 0;
	u32 score = UINT32_MAX;

	for (u32 i = 0; i < task->input_bits; i++)
	{
		u32 flip = 1u << i;

		if (!(support & flip))
			continue;

		u32 low  = ee_popcount_u64(ee_shannon_support(task, output, fixed | flip, value));
		u32 high = ee_popcount_u64(ee_shannon_support(task, output, fixed | flip, value | flip));

		if (low + high < score)
		{
			score = low + high;
			split = i;
		}
	}

	u32 flip = 1u << split;
	Ref r0   = zero;
	Ref r1   = zero;

	if (!ee_shannon_node(sh, output, fixed | flip, value, &r0) || !ee_shannon_node(sh, output, fixed | flip, value | flip, &r1))
		return false;

	if (ee_ref_equal(r0, r1))
	{
		*result = r0;
		return true;
	}

	Ref x = sh->global[split];
	Ref a = zero;
	Ref b = zero;
	Ref y = zero;

	if (!ee_strash_and(sh->out, sh->strash, x, r1, &a) || !ee_strash_and(sh->out, sh->strash, ee_ref_flip(x, 1), r0, &b) || !ee_strash_and(sh->out, sh->strash, ee_ref_flip(a, 1), ee_ref_flip(b, 1), &y))
		return false;

	*result      = ee_ref_flip(y, 1);
	sh->splits  += 1;

	return true;
}

static bool ee_shannon_build(Netlist* out, const Task* task, const Library* library, u32* leaves, u32* splits)
{
	static Strash strash;

	memset(&strash, 0, sizeof(strash));

	ee_net_init(out, task->input_count, task->input_widths, task->output_port_count, task->output_widths);

	Shannon sh = { task, library, out, &strash, { { 0 } }, 0, 0 };

	for (u32 i = 0, bit = 0; i < task->input_count; i++)
		for (u32 b = 0; b < task->input_widths[i]; b++)
			sh.global[bit++] = ee_ref(i, 0, b);

	for (u32 j = 0; j < out->output_count; j++)
		if (!ee_shannon_node(&sh, j, 0, 0, &out->outputs[j]))
			return false;

	ee_net_compact(out);

	*leaves = sh.leaves;
	*splits = sh.splits;

	return true;
}

#endif // EE_DECOMPOSE_H
