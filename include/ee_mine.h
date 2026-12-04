#ifndef EE_MINE_H
#define EE_MINE_H

#include "stdio.h"
#include "ee_nodes.h"
#include "ee_netlist.h"
#include "ee_library.h"

#define EE_CUT_SIZE         (4)
#define EE_CUT_ROOTS        (2)
#define EE_CUT_MIN_SIZE     (3)
#define EE_MAX_CUTS         (24)
#define EE_MAX_WINDOWS      (16384)
#define EE_MAX_PATTERNS     (512)
#define EE_BITSET_WORDS     (EE_NET_CAPACITY / 64)
#define EE_WINDOW_OUT_BITS  (16)

typedef struct Cut
{
	u32 leaves[EE_CUT_SIZE];
	u32 count;
} Cut;

typedef struct CutSet
{
	Cut cuts[EE_MAX_CUTS];
	u32 count;
} CutSet;

typedef struct Window
{
	u64       nodes[EE_BITSET_WORDS];
	u32       size;
	u32       cost;
	u32       input_count;
	Ref       inputs[EE_NODE_ARITY];
	u8        input_widths[EE_NODE_ARITY];
	u32       output_port_count;
	u8        output_widths[EE_MAX_PORTS];
	u32       output_count;
	Ref       outputs[EE_WINDOW_OUT_BITS];
	Signature signature;
} Window;

typedef struct Pattern
{
	u64     key;
	u32     count;
	u32     runs;
	u32     size;
	u32     cost;
	bool    hierarchical;
	Netlist body;
} Pattern;

typedef struct PatternTable
{
	Pattern* patterns;
	u32      count;
} PatternTable;

static bool ee_bit_get(const u64* bits, u32 i)
{
	return (bits[i >> 6] >> (i & 63)) & 1;
}

static void ee_bit_set(u64* bits, u32 i)
{
	bits[i >> 6] |= 1ull << (i & 63);
}

static bool ee_bits_overlap(const u64* a, const u64* b)
{
	for (u32 w = 0; w < EE_BITSET_WORDS; w++)
		if (a[w] & b[w])
			return true;

	return false;
}

static u32 ee_bit_key(Ref ref)
{
	return ((u32)ref.id << 8) | ((u32)ref.port << 4) | ref.offset;
}

static Ref ee_bit_ref(u32 key)
{
	return ee_ref(key >> 8, (key >> 4) & 15, key & 15);
}

static bool ee_in_window(const Netlist* net, const Window* window, Ref ref)
{
	return ee_net_is_node(net, ref) && ee_bit_get(window->nodes, ref.id - net->input_count);
}

static int ee_u32_order(const void* a, const void* b)
{
	u32 x = *(const u32*)a;
	u32 y = *(const u32*)b;

	return x < y ? -1 : (x > y ? 1 : 0);
}

static u32 ee_unique(u32* items, u32 count)
{
	qsort(items, count, sizeof(u32), ee_u32_order);

	u32 kept = 0;

	for (u32 i = 0; i < count; i++)
		if (kept == 0 || items[kept - 1] != items[i])
			items[kept++] = items[i];

	return kept;
}

static bool ee_window_extract(const Netlist* net, const Library* library, const Window* window, Netlist* body)
{
	u32 remap[EE_NET_CAPACITY];

	ee_net_init(body, window->input_count, window->input_widths, window->output_port_count, window->output_widths);

	for (u32 i = 0; i < net->node_count; i++)
	{
		if (!ee_bit_get(window->nodes, i))
			continue;

		const NetNode* node   = &net->nodes[i];
		const Module*  module = &library->modules[node->function];
		Ref            inputs[EE_NODE_ARITY];

		for (u32 k = 0; k < node->arity; k++)
		{
			Ref ref   = node->inputs[k];
			u32 width = module->input_widths[k];

			if (ref.id == EE_REF_ZERO)
			{
				inputs[k] = ref;
				continue;
			}

			if (ee_in_window(net, window, ref))
			{
				inputs[k] = ee_ref_flip(ee_ref(remap[ref.id - net->input_count], ref.port, ref.offset), ref.inverted);
				continue;
			}

			bool found = false;

			for (u32 q = 0; q < window->input_count && !found; q++)
			{
				Ref port = window->inputs[q];

				if (port.id == ref.id && port.port == ref.port && ref.offset >= port.offset && (u32)ref.offset + width <= (u32)port.offset + window->input_widths[q])
				{
					inputs[k] = ee_ref_flip(ee_ref(q, 0, ref.offset - port.offset), ref.inverted);
					found     = true;
				}
			}

			if (!found)
				return false;
		}

		remap[i] = ee_net_add(body, node->function, node->arity, inputs);
	}

	for (u32 j = 0; j < window->output_count; j++)
	{
		Ref ref = window->outputs[j];

		body->outputs[j] = ee_ref(remap[ref.id - net->input_count], ref.port, ref.offset);
	}

	return true;
}

static bool ee_window_finish(const Netlist* net, const Library* library, Window* window, bool bus_grouping, u32 max_roots, u32 min_size)
{
	u32 n = net->input_count;
	u32 leaves[EE_MAX_MODULE_BITS * EE_NODE_ARITY];
	u32 leaf_count = 0;
	u8  leaf_node[EE_NET_CAPACITY] = { 0 };

	window->size = 0;
	window->cost = 0;

	for (u32 i = 0; i < net->node_count; i++)
	{
		if (!ee_bit_get(window->nodes, i))
			continue;

		const NetNode* node   = &net->nodes[i];
		const Module*  module = &library->modules[node->function];

		window->size += 1;
		window->cost += module->cost;

		for (u32 k = 0; k < node->arity; k++)
		{
			Ref ref = node->inputs[k];

			if (ref.id == EE_REF_ZERO || ee_in_window(net, window, ref))
				continue;

			for (u32 b = 0; b < module->input_widths[k]; b++)
			{
				if (leaf_count == EE_MAX_MODULE_BITS * EE_NODE_ARITY)
					return false;

				leaves[leaf_count++] = ee_bit_key(ee_ref(ref.id, ref.port, ref.offset + b));
			}

			if (ref.id >= n)
				leaf_node[ref.id - n] = 1;
		}
	}

	if (window->size < min_size)
		return false;

	leaf_count = ee_unique(leaves, leaf_count);

	if (leaf_count == 0 || leaf_count > EE_MAX_MODULE_BITS)
		return false;

	window->input_count = 0;

	for (u32 i = 0; i < leaf_count;)
	{
		u32 j = i + 1;

		if (bus_grouping)
			while (j < leaf_count && leaves[j] == leaves[j - 1] + 1 && (leaves[j] >> 4) == (leaves[i] >> 4))
				j++;

		if (window->input_count == EE_NODE_ARITY)
			return false;

		window->inputs[window->input_count]       = ee_bit_ref(leaves[i]);
		window->input_widths[window->input_count] = (u8)(j - i);
		window->input_count++;
		i = j;
	}

	u32 roots[EE_NET_MAX_OUTPUT_BITS * EE_NODE_ARITY];
	u32 root_count = 0;

	for (u32 i = 0; i < net->node_count; i++)
	{
		if (ee_bit_get(window->nodes, i))
			continue;

		const NetNode* node   = &net->nodes[i];
		const Module*  module = &library->modules[node->function];

		for (u32 k = 0; k < node->arity; k++)
		{
			Ref ref = node->inputs[k];

			if (!ee_in_window(net, window, ref))
				continue;

			for (u32 b = 0; b < module->input_widths[k] && root_count < EE_NET_MAX_OUTPUT_BITS * EE_NODE_ARITY; b++)
				roots[root_count++] = ee_bit_key(ee_ref(ref.id, ref.port, ref.offset + b));
		}
	}

	for (u32 j = 0; j < net->output_count; j++)
		if (ee_in_window(net, window, net->outputs[j]))
			roots[root_count++] = ee_bit_key(net->outputs[j]);

	root_count = ee_unique(roots, root_count);

	if (root_count == 0 || root_count > max_roots || root_count > EE_WINDOW_OUT_BITS)
		return false;

	u8 placed[EE_NET_MAX_OUTPUT_BITS * EE_NODE_ARITY] = { 0 };

	window->output_port_count = 0;
	window->output_count      = 0;

	if (bus_grouping)
	{
		for (u32 p = 0, bit = 0; p < net->output_port_count; bit += net->output_widths[p], p++)
		{
			for (u32 b = 0; b < net->output_widths[p];)
			{
				Ref ref = net->outputs[bit + b];

				if (!ee_in_window(net, window, ref))
				{
					b++;
					continue;
				}

				u32 start = b;

				while (b < net->output_widths[p] && ee_in_window(net, window, net->outputs[bit + b]))
				{
					u32 key  = ee_bit_key(net->outputs[bit + b]);
					bool dup = false;

					for (u32 r = 0; r < root_count; r++)
						if (roots[r] == key && placed[r])
							dup = true;

					if (dup)
						break;

					for (u32 r = 0; r < root_count; r++)
						if (roots[r] == key)
							placed[r] = 1;

					window->outputs[window->output_count++] = net->outputs[bit + b];
					b++;
				}

				if (b == start)
				{
					b++;
					continue;
				}

				if (window->output_port_count == EE_MAX_PORTS)
					return false;

				window->output_widths[window->output_port_count++] = (u8)(b - start);
			}
		}
	}

	for (u32 r = 0; r < root_count;)
	{
		if (placed[r])
		{
			r++;
			continue;
		}

		u32 s = r + 1;

		if (bus_grouping)
			while (s < root_count && !placed[s] && roots[s] == roots[s - 1] + 1 && (roots[s] >> 4) == (roots[r] >> 4))
				s++;

		if (window->output_port_count == EE_MAX_PORTS)
			return false;

		for (u32 t = r; t < s; t++)
			window->outputs[window->output_count++] = ee_bit_ref(roots[t]);

		window->output_widths[window->output_port_count++] = (u8)(s - r);
		r = s;
	}

	u32 permutations = 1;

	for (u32 width = 1; width <= EE_MAX_WIDTH; width++)
	{
		u32 same = 0;

		for (u32 q = 0; q < window->input_count; q++)
			if (window->input_widths[q] == width)
				same++;

		if (same > 6)
			return false;

		for (u32 f = 2; f <= same; f++)
			permutations *= f;
	}

	if (permutations > EE_MAX_PERMUTATIONS)
		return false;

	u8 reach[EE_NET_CAPACITY] = { 0 };

	for (u32 i = 0; i < net->node_count; i++)
	{
		if (ee_bit_get(window->nodes, i))
			continue;

		const NetNode* node = &net->nodes[i];

		for (u32 k = 0; k < node->arity; k++)
		{
			Ref ref = node->inputs[k];

			if (!ee_net_is_node(net, ref))
				continue;

			if (ee_bit_get(window->nodes, ref.id - n) || reach[ref.id - n])
				reach[i] = 1;
		}

		if (reach[i] && leaf_node[i])
			return false;
	}

	Netlist* body = (Netlist*)malloc(sizeof(Netlist));

	assert(body != NULL);

	bool ok = ee_window_extract(net, library, window, body);

	if (ok)
		ee_signature(body, library, &window->signature);

	free(body);

	return ok;
}

static void ee_signal_cuts(const Netlist* net, const CutSet* node_cuts, const u8* cuttable, Ref ref, CutSet* out)
{
	out->count             = 1;
	out->cuts[0].count     = 1;
	out->cuts[0].leaves[0] = ee_bit_key(ref);

	if (!ee_net_is_node(net, ref) || !cuttable[ref.id - net->input_count])
		return;

	const CutSet* inner = &node_cuts[ref.id - net->input_count];

	for (u32 c = 0; c < inner->count && out->count < EE_MAX_CUTS; c++)
		out->cuts[out->count++] = inner->cuts[c];
}

static bool ee_cut_subset(const Cut* a, const Cut* b)
{
	u32 j = 0;

	for (u32 i = 0; i < a->count; i++)
	{
		while (j < b->count && b->leaves[j] < a->leaves[i])
			j++;

		if (j == b->count || b->leaves[j] != a->leaves[i])
			return false;
	}

	return true;
}

static bool ee_cut_merge(const Cut* a, const Cut* b, Cut* out)
{
	u32 i = 0;
	u32 j = 0;

	out->count = 0;

	while (i < a->count || j < b->count)
	{
		u32 next;

		if (j >= b->count || (i < a->count && a->leaves[i] < b->leaves[j]))
			next = a->leaves[i++];
		else if (i >= a->count || b->leaves[j] < a->leaves[i])
			next = b->leaves[j++];
		else
		{
			next = a->leaves[i];
			i++;
			j++;
		}

		if (out->count == EE_CUT_SIZE)
			return false;

		out->leaves[out->count++] = next;
	}

	return true;
}

static void ee_cutset_add(CutSet* set, const Cut* cut)
{
	for (u32 i = 0; i < set->count; i++)
		if (ee_cut_subset(&set->cuts[i], cut))
			return;

	u32 kept = 0;

	for (u32 i = 0; i < set->count; i++)
		if (!ee_cut_subset(cut, &set->cuts[i]))
			set->cuts[kept++] = set->cuts[i];

	set->count = kept;

	if (set->count < EE_MAX_CUTS)
		set->cuts[set->count++] = *cut;
}

static void ee_node_cuts(const Netlist* net, const Library* library, CutSet* node_cuts, u8* cuttable)
{
	for (u32 i = 0; i < net->node_count; i++)
	{
		const NetNode* node   = &net->nodes[i];
		const Module*  module = &library->modules[node->function];

		cuttable[i]        = module->output_bits == module->output_count && module->input_bits == module->input_count;
		node_cuts[i].count = 0;

		if (!cuttable[i])
			continue;

		CutSet partial = { 0 };

		partial.count = 1;

		for (u32 k = 0; k < node->arity; k++)
		{
			CutSet input = { 0 };
			CutSet next  = { 0 };

			ee_signal_cuts(net, node_cuts, cuttable, node->inputs[k], &input);

			for (u32 p = 0; p < partial.count; p++)
			{
				for (u32 c = 0; c < input.count; c++)
				{
					Cut merged;

					if (ee_cut_merge(&partial.cuts[p], &input.cuts[c], &merged))
						ee_cutset_add(&next, &merged);
				}
			}

			partial = next;
		}

		node_cuts[i] = partial;
	}
}

static bool ee_cone(const Netlist* net, const Cut* cut, const u32* roots, u32 root_count, u64* nodes)
{
	u32 n = net->input_count;
	u8  mark[EE_NET_CAPACITY] = { 0 };

	memset(nodes, 0, EE_BITSET_WORDS * sizeof(u64));

	for (u32 r = 0; r < root_count; r++)
		mark[ee_bit_ref(roots[r]).id - n] = 1;

	for (u32 i = net->node_count; i-- > 0;)
	{
		if (!mark[i])
			continue;

		ee_bit_set(nodes, i);

		for (u32 k = 0; k < net->nodes[i].arity; k++)
		{
			Ref  ref     = net->nodes[i].inputs[k];
			bool is_leaf = false;

			for (u32 c = 0; c < cut->count; c++)
				is_leaf = is_leaf || cut->leaves[c] == ee_bit_key(ref);

			if (is_leaf || ref.id == EE_REF_ZERO)
				continue;

			if (ref.id < n)
				return false;

			mark[ref.id - n] = 1;
		}
	}

	return true;
}

static u32 ee_windows_cuts(const Netlist* net, const Library* library, Window* windows, u32 count, u32 capacity)
{
	static CutSet node_cuts[EE_NET_CAPACITY];
	static u8     cuttable[EE_NET_CAPACITY];

	u32 n = net->input_count;

	ee_node_cuts(net, library, node_cuts, cuttable);

	for (u32 i = 0; i < net->node_count; i++)
	{
		if (!cuttable[i])
			continue;

		for (u32 j = i; j < net->node_count; j++)
		{
			if (!cuttable[j])
				continue;

			u32 ports_i = library->modules[net->nodes[i].function].output_count;
			u32 ports_j = library->modules[net->nodes[j].function].output_count;

			for (u32 p = 0; p < ports_i; p++)
			{
				for (u32 q = 0; q < ports_j; q++)
				{
					bool single = j == i && q == p;

					if (j == i && q < p)
						continue;

					u32 roots[2] = { ee_bit_key(ee_ref(n + i, p, 0)), ee_bit_key(ee_ref(n + j, q, 0)) };

					for (u32 a = 0; a < node_cuts[i].count; a++)
					{
						for (u32 b = 0; b < node_cuts[j].count && count < capacity; b++)
						{
							const Cut* cut = &node_cuts[i].cuts[a];

							if (single && b != a)
								continue;

							if (!single && (cut->count != node_cuts[j].cuts[b].count || memcmp(cut->leaves, node_cuts[j].cuts[b].leaves, cut->count * sizeof(u32)) != 0))
								continue;

							Window* window = &windows[count];

							memset(window, 0, sizeof(Window));

							if (!ee_cone(net, cut, roots, single ? 1 : 2, window->nodes))
								continue;

							if (ee_window_finish(net, library, window, false, EE_CUT_ROOTS, EE_CUT_MIN_SIZE))
								count++;
						}
					}
				}
			}
		}
	}

	return count;
}

static bool ee_connected(const Netlist* net, u32 a, u32 b)
{
	u32 n = net->input_count;

	for (u32 k = 0; k < net->nodes[b].arity; k++)
		if (ee_net_is_node(net, net->nodes[b].inputs[k]) && net->nodes[b].inputs[k].id == n + a)
			return true;

	for (u32 k = 0; k < net->nodes[a].arity; k++)
		if (ee_net_is_node(net, net->nodes[a].inputs[k]) && net->nodes[a].inputs[k].id == n + b)
			return true;

	return false;
}

static u32 ee_windows_groups(const Netlist* net, const Library* library, Window* windows, u32 count, u32 capacity)
{
	u32 v = net->node_count;

	for (u32 a = 0; a < v; a++)
	{
		for (u32 b = a + 1; b < v; b++)
		{
			bool ab = ee_connected(net, a, b);

			if (ab && count < capacity)
			{
				Window* window = &windows[count];

				memset(window, 0, sizeof(Window));
				ee_bit_set(window->nodes, a);
				ee_bit_set(window->nodes, b);

				if (ee_window_finish(net, library, window, true, EE_WINDOW_OUT_BITS, 2))
					count++;
			}

			for (u32 c = b + 1; c < v && count < capacity; c++)
			{
				u32 links = (ab ? 1 : 0) + (ee_connected(net, a, c) ? 1 : 0) + (ee_connected(net, b, c) ? 1 : 0);

				if (links < 2)
					continue;

				Window* window = &windows[count];

				memset(window, 0, sizeof(Window));
				ee_bit_set(window->nodes, a);
				ee_bit_set(window->nodes, b);
				ee_bit_set(window->nodes, c);

				if (ee_window_finish(net, library, window, true, EE_WINDOW_OUT_BITS, 2))
					count++;
			}
		}
	}

	return count;
}

static bool ee_net_flat(const Netlist* net)
{
	return ee_net_count_function(net, EE_GATE) == net->node_count;
}

static u32 ee_windows_collect(const Netlist* net, const Library* library, Window* windows, u32 capacity)
{
	u32 count = ee_windows_cuts(net, library, windows, 0, capacity);

	if (!ee_net_flat(net))
		count = ee_windows_groups(net, library, windows, count, capacity);

	return count;
}

static PatternTable ee_patterns_new(void)
{
	PatternTable table = { 0 };

	table.patterns = (Pattern*)calloc(EE_MAX_PATTERNS, sizeof(Pattern));

	assert(table.patterns != NULL);

	return table;
}

static void ee_patterns_free(PatternTable* table)
{
	free(table->patterns);

	table->patterns = NULL;
	table->count    = 0;
}

static u32 ee_window_first(const Window* window)
{
	for (u32 i = 0; i < EE_NET_CAPACITY; i++)
		if (ee_bit_get(window->nodes, i))
			return i;

	return EE_NET_CAPACITY;
}

static int ee_window_order(const void* a, const void* b)
{
	const Window* x = (const Window*)a;
	const Window* y = (const Window*)b;

	if (x->size != y->size)
		return (int)y->size - (int)x->size;

	return (int)ee_window_first(x) - (int)ee_window_first(y);
}

static void ee_mine_netlist(PatternTable* table, const Netlist* net, const Library* library)
{
	static Window windows[EE_MAX_WINDOWS];
	static u64    taken[EE_MAX_PATTERNS][EE_BITSET_WORDS];
	static u8     seen[EE_MAX_PATTERNS];

	u32 count = ee_windows_collect(net, library, windows, EE_MAX_WINDOWS);

	qsort(windows, count, sizeof(Window), ee_window_order);
	memset(taken, 0, sizeof(taken));
	memset(seen, 0, sizeof(seen));

	for (u32 w = 0; w < count; w++)
	{
		const Window* window = &windows[w];

		if (ee_library_find(library, window->signature.key) >= 0)
			continue;

		s32 index = -1;

		for (u32 i = 0; i < table->count && index < 0; i++)
			if (table->patterns[i].key == window->signature.key)
				index = (s32)i;

		if (index < 0)
		{
			if (table->count == EE_MAX_PATTERNS)
				continue;

			index = (s32)table->count++;

			Pattern* fresh = &table->patterns[index];

			fresh->key   = window->signature.key;
			fresh->count = 0;
			fresh->runs  = 0;
			fresh->size  = window->size;
			fresh->cost  = UINT32_MAX;
		}

		Pattern* pattern = &table->patterns[index];

		if (ee_bits_overlap(taken[index], window->nodes))
			continue;

		for (u32 i = 0; i < EE_BITSET_WORDS; i++)
			taken[index][i] |= window->nodes[i];

		pattern->count += 1;
		pattern->runs  += seen[index] ? 0 : 1;
		pattern->size   = window->size < pattern->size ? window->size : pattern->size;
		seen[index]     = 1;

		if (window->cost < pattern->cost && ee_window_extract(net, library, window, &pattern->body))
		{
			pattern->cost         = window->cost;
			pattern->hierarchical = !ee_net_flat(&pattern->body);
			ee_net_reorder(&pattern->body, &window->signature);
		}
	}
}

static s64 ee_gain(u32 count, u32 size)
{
	return (s64)count * ((s64)size - 1) - (s64)size;
}

static s64 ee_gain_inside(u32 count, u32 runs, u32 size)
{
	return ee_gain(count > runs ? count - runs : 0, size);
}

static u32 ee_mine_extend(Library* library, const PatternTable* table, u32 max_new, u32* added)
{
	u8  used[EE_MAX_PATTERNS] = { 0 };
	u32 count = 0;

	for (u32 pass = 0; count < max_new && library->count < EE_MAX_MODULES; pass++)
	{
		s32 best      = -1;
		s64 best_gain = 0;

		for (u32 i = 0; i < table->count; i++)
		{
			const Pattern* pattern = &table->patterns[i];
			s64            gain    = ee_gain_inside(pattern->count, pattern->runs, pattern->cost);

			if (used[i] || gain <= best_gain || pattern->cost == UINT32_MAX)
				continue;

			if (pass == 0 && !pattern->hierarchical)
				continue;

			if (ee_library_find(library, pattern->key) >= 0)
				continue;

			best      = (s32)i;
			best_gain = gain;
		}

		if (best < 0 && pass == 0)
			continue;

		if (best < 0)
			break;

		used[best] = 1;

		const Pattern* pattern = &table->patterns[best];
		u32            index   = ee_library_add(library, &pattern->body);
		const Module*  module  = &library->modules[index];

		assert(module->key == pattern->key);

		printf("added %-16s %2u>%-2u bits  level %u  cost %3u  seen %3u in %2u solutions  size %2u  gain %lld\n", module->name, module->input_bits, module->output_bits, module->level, module->cost, pattern->count, pattern->runs, pattern->size, (long long)best_gain);

		added[count++] = index;
	}

	return count;
}

static bool ee_map_root(const Window* window, const Module* module, Ref bit, Ref* mapped, u32 instance)
{
	for (u32 p = 0; p < window->output_port_count; p++)
	{
		u32 port  = window->signature.output_order[p];
		u32 own   = module->signature.output_order[p];
		u32 flip  = window->signature.output_flip[port] ^ module->signature.output_flip[own];
		u32 start = ee_module_port_offset(window->output_widths, port);

		for (u32 b = 0; b < window->output_widths[port]; b++)
		{
			if (ee_ref_same(window->outputs[start + b], bit))
			{
				*mapped = ee_ref_flip(ee_ref(instance, own, b), flip ^ window->outputs[start + b].inverted);
				return true;
			}
		}
	}

	return false;
}

static bool ee_map_slice(const Netlist* net, const Window* window, const Module* replacement, Ref ref, u32 width, u32 instance, const u32* remap, Ref* mapped)
{
	if (!ee_in_window(net, window, ref))
	{
		*mapped = ref;

		if (ee_net_is_node(net, ref))
			mapped->id = (u16)(net->input_count + remap[ref.id - net->input_count]);

		return true;
	}

	Ref first;

	if (!ee_map_root(window, replacement, ref, &first, instance))
		return false;

	for (u32 b = 1; b < width; b++)
	{
		Ref next;

		if (!ee_map_root(window, replacement, ee_ref(ref.id, ref.port, ref.offset + b), &next, instance))
			return false;

		if (next.port != first.port || next.offset != first.offset + b)
			return false;
	}

	*mapped = ee_ref_flip(first, ref.inverted);

	return true;
}

static bool ee_net_replace(Netlist* net, const Window* window, u32 module_index, const Library* library)
{
	static Netlist tmp;

	const Module* replacement = &library->modules[module_index];

	u32 n = net->input_count;
	u32 remap[EE_NET_CAPACITY];
	u32 kept = 0;

	for (u32 i = 0; i < net->node_count; i++)
		if (!ee_bit_get(window->nodes, i))
			remap[i] = kept++;

	ee_net_init(&tmp, n, net->input_widths, net->output_port_count, net->output_widths);

	u32 instance = n + kept;

	for (u32 i = 0; i < net->node_count; i++)
	{
		if (ee_bit_get(window->nodes, i))
			continue;

		NetNode       node   = net->nodes[i];
		const Module* module = &library->modules[node.function];

		for (u32 k = 0; k < node.arity; k++)
			if (node.inputs[k].id != EE_REF_ZERO && !ee_map_slice(net, window, replacement, node.inputs[k], module->input_widths[k], instance, remap, &node.inputs[k]))
				return false;

		tmp.nodes[tmp.node_count++] = node;
	}

	Ref inputs[EE_NODE_ARITY];

	for (u32 j = 0; j < window->input_count; j++)
	{
		u32 q   = window->signature.input_order[j];
		u32 own = replacement->signature.input_order[j];
		Ref ref = window->inputs[q];

		if (ee_net_is_node(net, ref))
			ref.id = (u16)(n + remap[ref.id - n]);

		inputs[own] = ee_ref_flip(ref, window->signature.input_flip[q] ^ replacement->signature.input_flip[own]);
	}

	ee_net_add(&tmp, module_index, window->input_count, inputs);

	for (u32 j = 0; j < net->output_count; j++)
	{
		tmp.outputs[j] = net->outputs[j];

		if (net->outputs[j].id != EE_REF_ZERO && !ee_map_slice(net, window, replacement, net->outputs[j], 1, instance, remap, &tmp.outputs[j]))
			return false;
	}

	if (!ee_net_sort(&tmp))
		return false;

	ee_net_compact(&tmp);

	u32  bits   = ee_net_input_bits(net);
	u32  words  = ee_words_for_bits(bits);
	u64* before = (u64*)malloc((size_t)net->output_count * words * sizeof(u64));
	u64* after  = (u64*)malloc((size_t)net->output_count * words * sizeof(u64));

	assert(before != NULL && after != NULL);

	ee_net_truth(net, library, before);
	ee_net_truth(&tmp, library, after);

	bool same = memcmp(before, after, (size_t)net->output_count * words * sizeof(u64)) == 0;

	free(before);
	free(after);

	if (!same)
		return false;

	*net = tmp;

	return true;
}

static u32 ee_net_rewrite(Netlist* net, const Library* library)
{
	static Window windows[EE_MAX_WINDOWS];

	u32  replaced = 0;
	bool changed  = true;

	while (changed)
	{
		u32 count = ee_windows_collect(net, library, windows, EE_MAX_WINDOWS);

		qsort(windows, count, sizeof(Window), ee_window_order);

		changed = false;

		for (u32 w = 0; w < count && !changed; w++)
		{
			s32 module = ee_library_find(library, windows[w].signature.key);

			if (module <= EE_GATE)
				continue;

			changed = ee_net_replace(net, &windows[w], (u32)module, library);
		}

		replaced += changed ? 1 : 0;
	}

	return replaced;
}

static void ee_net_remove_function(Netlist* net, u32 function)
{
	for (u32 i = 0; i < net->node_count; i++)
	{
		assert(net->nodes[i].function != function);

		if (net->nodes[i].function > function)
			net->nodes[i].function--;
	}
}

static u32 ee_library_prune(Library* library, Netlist* nets, u32 net_count)
{
	static Netlist tmp;

	u32 removed = 0;

	for (u32 m = library->count; m-- > 1;)
	{
		Module* module = &library->modules[m];
		u32     uses   = 0;
		u32     runs   = 0;

		if (module->pinned)
			continue;

		for (u32 i = 0; i < net_count; i++)
		{
			u32 here = ee_net_count_function(&nets[i], m);

			uses += here;
			runs += here > 0 ? 1 : 0;
		}

		for (u32 j = m + 1; j < library->count; j++)
			uses += ee_net_count_function(&library->modules[j].body, m);

		s64 gain = ee_gain_inside(uses, runs, module->cost);

		if (gain > 0)
			continue;

		bool ok = true;

		for (u32 i = 0; i < net_count && ok; i++)
			if (ee_net_count_function(&nets[i], m) > 0)
				ok = ee_net_inline(&tmp, &nets[i], library, (s32)m);

		for (u32 j = m + 1; j < library->count && ok; j++)
			if (ee_net_count_function(&library->modules[j].body, m) > 0)
				ok = ee_net_inline(&tmp, &library->modules[j].body, library, (s32)m);

		if (!ok)
			continue;

		printf("pruned %-16s uses %u  gain %lld\n", module->name, uses, (long long)gain);

		for (u32 i = 0; i < net_count; i++)
		{
			if (ee_net_count_function(&nets[i], m) == 0)
				continue;

			ee_net_inline(&tmp, &nets[i], library, (s32)m);
			nets[i] = tmp;
		}

		for (u32 j = m + 1; j < library->count; j++)
		{
			if (ee_net_count_function(&library->modules[j].body, m) == 0)
				continue;

			ee_net_inline(&tmp, &library->modules[j].body, library, (s32)m);
			library->modules[j].body = tmp;
		}

		free(library->modules[m].truth);

		for (u32 j = m + 1; j < library->count; j++)
			library->modules[j - 1] = library->modules[j];

		library->count--;
		library->modules[library->count].truth = NULL;

		for (u32 i = 0; i < net_count; i++)
			ee_net_remove_function(&nets[i], m);

		for (u32 j = m; j < library->count; j++)
		{
			ee_net_remove_function(&library->modules[j].body, m);
			ee_module_finalize(library, j);
		}

		removed++;
	}

	return removed;
}

#endif // EE_MINE_H
