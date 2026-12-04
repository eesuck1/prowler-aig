#ifndef EE_LIBRARY_H
#define EE_LIBRARY_H

#include "stdio.h"
#include "ee_nodes.h"
#include "ee_netlist.h"
#include "ee_simd.h"

#define EE_MAX_MODULES      (256)
#define EE_NAME_LENGTH      (24)
#define EE_MAX_MODULE_BITS  (16)
#define EE_MAX_WORDS        (1024)
#define EE_MAX_PERMUTATIONS (720)
#define EE_SIGNATURE_TIES   (4)

#if EE_COST_AIG
#define EE_COST_UNIT        "AND"
#define EE_GATE_TRUTH       (0x8)
#else
#define EE_COST_UNIT        "NAND"
#define EE_GATE_TRUTH       (0x7)
#endif

typedef struct Signature
{
	u64 key;
	u32 input_order[EE_NODE_ARITY];
	u32 output_order[EE_MAX_PORTS];
	u8  input_flip[EE_NODE_ARITY];
	u8  output_flip[EE_MAX_PORTS];
} Signature;

#ifndef EE_PORT_BUCKETS
#define EE_PORT_BUCKETS     (1)
#endif

typedef struct PortFit
{
	u8 count[EE_MAX_WIDTH + 1];
	u8 ports[EE_MAX_WIDTH + 1][EE_MAX_PORTS];
} PortFit;

static void ee_port_fit_build(PortFit* fit, u32 port_count, const u8* widths)
{
	memset(fit, 0, sizeof(*fit));

	for (u32 w = 1; w <= EE_MAX_WIDTH; w++)
		for (u32 p = 0; p < port_count; p++)
			if (widths[p] >= w)
				fit->ports[w][fit->count[w]++] = (u8)p;
}

static Ref ee_port_fit_pick(const PortFit* fit, const u8* widths, Ref gene, u32 width)
{
	assert(width >= 1 && width <= EE_MAX_WIDTH);

	u32 count = fit->count[width];

	if (count == 0)
		return ee_ref(EE_REF_ZERO, 0, 0);

	u32 port = fit->ports[width][gene.port % count];

	return ee_ref_flip(ee_ref(gene.id, port, gene.offset % (widths[port] - width + 1)), width == 1 ? gene.inverted : 0);
}

typedef struct Module
{
	char      name[EE_NAME_LENGTH];
	u32       input_count;
	u8        input_widths[EE_NODE_ARITY];
	u32       output_count;
	u8        output_widths[EE_MAX_PORTS];
	u32       input_bits;
	u32       output_bits;
	u32       level;
	u32       cost;
	u32       words;
	u64*      truth;
	u64       key;
	bool      pinned;
	Signature signature;
	PortFit   fit;
	Netlist   body;
} Module;

typedef struct Library
{
	Module* modules;
	u32     count;
} Library;


static const u64 ee_zero_column[EE_MAX_WORDS] = { 0 };

static u32 ee_words_for_bits(u32 bits)
{
	return bits <= 6 ? 1 : 1u << (bits - 6);
}

static u64 ee_row_mask(u32 bits)
{
	return bits >= 6 ? ~0ull : (1ull << (1u << bits)) - 1;
}

static void ee_pattern_column(u32 k, u32 bits, u64* out)
{
	u32 words = ee_words_for_bits(bits);
	u64 mask  = ee_row_mask(bits);

	for (u32 w = 0; w < words; w++)
	{
		u64 value = 0;

		if (k < 6)
		{
			for (u32 j = 0; j < 64; j++)
				value |= (u64)((j >> k) & 1) << j;
		}
		else
			value = ((w >> (k - 6)) & 1) ? ~0ull : 0;

		out[w] = value & mask;
	}
}

static u64 ee_hash(u64 hash, u64 value)
{
	for (u32 i = 0; i < 8; i++)
	{
		hash ^= (value >> (8 * i)) & 0xFF;
		hash *= 0x100000001B3ULL;
	}

	return hash;
}

static Library ee_library_new(void)
{
	Library library = { 0 };

	library.modules = (Module*)calloc(EE_MAX_MODULES, sizeof(Module));

	assert(library.modules != NULL);

	Module* nand = &library.modules[EE_GATE];

	snprintf(nand->name, EE_NAME_LENGTH, "%s", EE_COST_UNIT);

	nand->input_count      = 2;
	nand->input_widths[0]  = 1;
	nand->input_widths[1]  = 1;
	nand->output_count     = 1;
	nand->output_widths[0] = 1;

	ee_port_fit_build(&nand->fit, 1, nand->output_widths);
	nand->input_bits       = 2;
	nand->output_bits      = 1;
	nand->level            = 0;
	nand->cost             = 1;
	nand->words            = 1;
	nand->truth            = (u64*)calloc(1, sizeof(u64));

	assert(nand->truth != NULL);

	nand->truth[0] = EE_GATE_TRUTH;

	library.count = 1;

	return library;
}

static void ee_library_free(Library* library)
{
	for (u32 i = 0; i < library->count; i++)
		free(library->modules[i].truth);

	free(library->modules);

	library->modules = NULL;
	library->count   = 0;
}

static u32 ee_module_port_offset(const u8* widths, u32 port)
{
	u32 offset = 0;

	for (u32 p = 0; p < port; p++)
		offset += widths[p];

	return offset;
}

static void ee_net_eval(const Netlist* net, const Library* library, const u64* const* inputs, u32 words, u64** outputs);

static void ee_eval_module(const Library* library, u32 function, const u64* const* inputs, u64** outputs, u32 words)
{
	const Module* module = &library->modules[function];

	if (function == EE_GATE)
	{
		if (EE_COST_AIG)
			ee_kernel_and(outputs[0], inputs[0], inputs[1], words);
		else
			ee_kernel_nand(outputs[0], inputs[0], inputs[1], words);

		return;
	}

	if (module->input_bits <= EE_LUT_MAX_ARITY)
	{
		for (u32 j = 0; j < module->output_bits; j++)
			ee_kernel_lut(outputs[j], module->truth[j], module->input_bits, inputs, words);

		return;
	}

	ee_net_eval(&module->body, library, inputs, words, outputs);
}

typedef struct Columns
{
	u32  id_count;
	u32  base[EE_NET_MAX_INPUTS + EE_NET_CAPACITY + 1];
	u64* data;
	u32  words;
} Columns;

static void ee_columns_layout(Columns* columns, const Netlist* net, const Library* library, u32 words)
{
	u32 total = 0;

	columns->id_count = net->input_count + net->node_count;
	columns->words    = words;

	for (u32 i = 0; i < net->input_count; i++)
	{
		columns->base[i]  = total;
		total            += net->input_widths[i];
	}

	for (u32 i = 0; i < net->node_count; i++)
	{
		columns->base[net->input_count + i]  = total;
		total                               += library->modules[net->nodes[i].function].output_bits;
	}

	columns->base[columns->id_count] = total;
	columns->data                    = (u64*)malloc((size_t)(total > 0 ? total : 1) * words * sizeof(u64));

	assert(columns->data != NULL);
}

static const u64* ee_column(const Columns* columns, const Netlist* net, const Library* library, Ref ref, u32 bit)
{
	if (ref.id == EE_REF_ZERO)
		return ee_zero_column;

	u32 offset = ref.offset + bit;

	if (ref.id >= net->input_count)
		offset += ee_module_port_offset(library->modules[net->nodes[ref.id - net->input_count].function].output_widths, ref.port);

	return columns->data + (size_t)(columns->base[ref.id] + offset) * columns->words;
}

static void ee_net_eval(const Netlist* net, const Library* library, const u64* const* inputs, u32 words, u64** outputs)
{
	Columns* columns = (Columns*)malloc(sizeof(Columns));

	assert(columns != NULL);
	assert(words <= EE_MAX_WORDS);

	ee_columns_layout(columns, net, library, words);

	u32 bit = 0;

	for (u32 i = 0; i < net->input_count; i++)
		for (u32 b = 0; b < net->input_widths[i]; b++)
			ee_kernel_copy(columns->data + (size_t)(columns->base[i] + b) * words, inputs[bit++], words);

	u64* flipped = (u64*)malloc((size_t)EE_MAX_MODULE_BITS * words * sizeof(u64));

	assert(flipped != NULL);

	for (u32 i = 0; i < net->node_count; i++)
	{
		const NetNode* node   = &net->nodes[i];
		const Module*  module = &library->modules[node->function];
		const u64*     in[EE_MAX_MODULE_BITS];
		u64*           out[EE_MAX_MODULE_BITS];
		u32            count = 0;

		for (u32 k = 0; k < module->input_count; k++)
		{
			for (u32 b = 0; b < module->input_widths[k]; b++, count++)
			{
				in[count] = ee_column(columns, net, library, node->inputs[k], b);

				if (node->inputs[k].inverted)
				{
					ee_kernel_not(flipped + (size_t)count * words, in[count], words);
					in[count] = flipped + (size_t)count * words;
				}
			}
		}

		for (u32 j = 0; j < module->output_bits; j++)
			out[j] = columns->data + (size_t)(columns->base[net->input_count + i] + j) * words;

		ee_eval_module(library, node->function, in, out, words);
	}

	for (u32 j = 0; j < net->output_count; j++)
	{
		const u64* column = ee_column(columns, net, library, net->outputs[j], 0);

		if (net->outputs[j].inverted)
			ee_kernel_not(outputs[j], column, words);
		else
			ee_kernel_copy(outputs[j], column, words);
	}

	free(flipped);
	free(columns->data);
	free(columns);
}

static void ee_net_truth(const Netlist* net, const Library* library, u64* truth)
{
	u32  bits  = ee_net_input_bits(net);
	u32  words = ee_words_for_bits(bits);
	u64  mask  = ee_row_mask(bits);
	u64* patterns = (u64*)malloc((size_t)(bits > 0 ? bits : 1) * words * sizeof(u64));

	const u64* in[EE_NET_MAX_INPUTS * EE_MAX_WIDTH];
	u64*       out[EE_NET_MAX_OUTPUT_BITS];

	assert(patterns != NULL);
	assert(bits <= EE_MAX_MODULE_BITS);

	for (u32 k = 0; k < bits; k++)
	{
		ee_pattern_column(k, bits, patterns + (size_t)k * words);
		in[k] = patterns + (size_t)k * words;
	}

	for (u32 j = 0; j < net->output_count; j++)
		out[j] = truth + (size_t)j * words;

	ee_net_eval(net, library, in, words, out);

	for (u32 j = 0; j < net->output_count; j++)
		truth[(size_t)j * words + words - 1] &= words == 1 ? mask : ~0ull;

	free(patterns);
}

static u32 ee_node_cost(const Library* library, u32 function, Ref a, Ref b)
{
	if (EE_COST_AIG && function == EE_GATE && ee_ref_equal(a, b))
		return 0;

	return library->modules[function].cost;
}

static u32 ee_net_cost(const Netlist* net, const Library* library)
{
	u32 cost = 0;

	for (u32 i = 0; i < net->node_count; i++)
	{
		const NetNode* node = &net->nodes[i];

		cost += ee_node_cost(library, node->function, node->inputs[0], node->inputs[node->arity > 1 ? 1 : 0]);
	}

	return cost;
}

static int ee_truth_compare(const u64* a, const u64* b, u32 count)
{
	for (u32 i = 0; i < count; i++)
		if (a[i] != b[i])
			return a[i] < b[i] ? -1 : 1;

	return 0;
}

static bool ee_next_permutation(u32* items, u32 count)
{
	if (count < 2)
		return false;

	u32 i = count - 1;

	while (i > 0 && items[i - 1] >= items[i])
		i--;

	if (i == 0)
		return false;

	u32 j = count - 1;

	while (items[j] <= items[i - 1])
		j--;

	u32 swap = items[i - 1];

	items[i - 1] = items[j];
	items[j]     = swap;

	for (u32 a = i, b = count - 1; a < b; a++, b--)
	{
		swap     = items[a];
		items[a] = items[b];
		items[b] = swap;
	}

	return true;
}

static u32 ee_count_ones(u64 value)
{
	value = value - ((value >> 1) & 0x5555555555555555ull);
	value = (value & 0x3333333333333333ull) + ((value >> 2) & 0x3333333333333333ull);
	value = (value + (value >> 4)) & 0x0F0F0F0F0F0F0F0Full;

	return (u32)((value * 0x0101010101010101ull) >> 56);
}

static void ee_column_flip_input(u64* column, u32 words, u32 bit)
{
	static const u64 masks[6] = { 0x5555555555555555ull, 0x3333333333333333ull, 0x0F0F0F0F0F0F0F0Full, 0x00FF00FF00FF00FFull, 0x0000FFFF0000FFFFull, 0x00000000FFFFFFFFull };

	if (bit < 6)
	{
		u32 shift = 1u << bit;

		for (u32 w = 0; w < words; w++)
			column[w] = ((column[w] & masks[bit]) << shift) | ((column[w] >> shift) & masks[bit]);

		return;
	}

	u32 stride = 1u << (bit - 6);

	for (u32 w = 0; w < words; w++)
	{
		if (w & stride)
			continue;

		u64 swap = column[w];

		column[w]          = column[w | stride];
		column[w | stride] = swap;
	}
}

typedef struct SignatureSearch
{
	const Netlist* body;
	u32            words;
	u32            obits;
	u64*           sorted;
	u64*           best;
	bool           found;
} SignatureSearch;

static void ee_signature_consider(SignatureSearch* search, const u64* truth, const u32* current, const u8* in_flip, const u8* out_flip, Signature* signature)
{
	const Netlist* body  = search->body;
	u32            words = search->words;
	u32            obits = search->obits;
	u32            out_order[EE_MAX_PORTS];
	u32            out_base[EE_MAX_PORTS];

	for (u32 p = 0; p < body->output_port_count; p++)
	{
		out_order[p] = p;
		out_base[p]  = ee_module_port_offset(body->output_widths, p);
	}

	for (u32 a = 1; a < body->output_port_count; a++)
	{
		for (u32 b = a; b > 0; b--)
		{
			u32 x  = out_order[b - 1];
			u32 y  = out_order[b];
			int wc = (int)body->output_widths[y] - (int)body->output_widths[x];

			if (wc < 0)
				break;

			if (wc == 0 && ee_truth_compare(truth + (size_t)out_base[y] * words, truth + (size_t)out_base[x] * words, body->output_widths[x] * words) >= 0)
				break;

			out_order[b - 1] = y;
			out_order[b]     = x;
		}
	}

	u32 cursor = 0;

	for (u32 p = 0; p < body->output_port_count; p++)
	{
		u32 port = out_order[p];

		memcpy(search->sorted + (size_t)cursor * words, truth + (size_t)out_base[port] * words, (size_t)body->output_widths[port] * words * sizeof(u64));
		cursor += body->output_widths[port];
	}

	if (search->found && ee_truth_compare(search->sorted, search->best, obits * words) >= 0)
		return;

	search->found = true;

	memcpy(search->best, search->sorted, (size_t)obits * words * sizeof(u64));

	for (u32 j = 0; j < body->input_count; j++)
	{
		signature->input_order[j] = current[j];
		signature->input_flip[j]  = in_flip[j];
	}

	for (u32 p = 0; p < body->output_port_count; p++)
	{
		signature->output_order[p] = out_order[p];
		signature->output_flip[p]  = out_flip[p];
	}
}

static void ee_signature_polarities(SignatureSearch* search, const u64* truth, u64* work, u64* candidate, const u64* patterns, const u32* base, u32 bits, const u32* current, Signature* signature)
{
	const Netlist* body  = search->body;
	u32            words = search->words;
	u32            obits = search->obits;
	u64            last  = ee_row_mask(bits);
	u32            rows  = 1u << bits;
	u8             out_flip[EE_MAX_PORTS]      = { 0 };
	u8             in_flip[EE_NET_MAX_INPUTS] = { 0 };
	u32            out_ties[EE_SIGNATURE_TIES];
	u32            in_ties[EE_SIGNATURE_TIES];
	u32            out_tie_count = 0;

	for (u32 p = 0; EE_COST_AIG && p < body->output_port_count; p++)
	{
		if (body->output_widths[p] != 1)
			continue;

		const u64* column = truth + (size_t)ee_module_port_offset(body->output_widths, p) * words;
		u32        ones   = 0;

		for (u32 w = 0; w < words; w++)
			ones += ee_count_ones(column[w]);

		if (2 * ones > rows)
			out_flip[p] = 1;
		else if (2 * ones == rows && out_tie_count < EE_SIGNATURE_TIES)
			out_ties[out_tie_count++] = p;
	}

	for (u32 combo = 0; combo < (1u << out_tie_count); combo++)
	{
		for (u32 t = 0; t < out_tie_count; t++)
			out_flip[out_ties[t]] = (u8)((combo >> t) & 1u);

		memcpy(work, truth, (size_t)obits * words * sizeof(u64));

		for (u32 p = 0; p < body->output_port_count; p++)
		{
			if (!out_flip[p])
				continue;

			u64* column = work + (size_t)ee_module_port_offset(body->output_widths, p) * words;

			for (u32 w = 0; w < words; w++)
				column[w] = ~column[w] & (w + 1 == words ? last : ~0ull);
		}

		u32 in_tie_count = 0;

		for (u32 i = 0; i < body->input_count; i++)
		{
			in_flip[i] = 0;

			if (!EE_COST_AIG || body->input_widths[i] != 1)
				continue;

			const u64* pattern = patterns + (size_t)base[i] * words;
			s64        delta   = 0;

			for (u32 j = 0; j < obits; j++)
			{
				for (u32 w = 0; w < words; w++)
				{
					u64 column = work[(size_t)j * words + w];

					delta += (s64)ee_count_ones(column & pattern[w]) - (s64)ee_count_ones(column & ~pattern[w]);
				}
			}

			if (delta < 0)
				in_flip[i] = 1;
			else if (delta == 0 && in_tie_count < EE_SIGNATURE_TIES)
				in_ties[in_tie_count++] = i;
		}

		for (u32 choice = 0; choice < (1u << in_tie_count); choice++)
		{
			for (u32 t = 0; t < in_tie_count; t++)
				in_flip[in_ties[t]] = (u8)((choice >> t) & 1u);

			memcpy(candidate, work, (size_t)obits * words * sizeof(u64));

			for (u32 i = 0; i < body->input_count; i++)
				if (in_flip[i])
					for (u32 j = 0; j < obits; j++)
						ee_column_flip_input(candidate + (size_t)j * words, words, base[i]);

			ee_signature_consider(search, candidate, current, in_flip, out_flip, signature);
		}
	}
}

static void ee_signature(const Netlist* body, const Library* library, Signature* signature)
{
	u32 ports = body->input_count;
	u32 bits  = ee_net_input_bits(body);
	u32 words = ee_words_for_bits(bits);
	u32 obits = body->output_count;

	u32 base[EE_NET_MAX_INPUTS];
	u32 order[EE_NET_MAX_INPUTS];

	assert(bits <= EE_MAX_MODULE_BITS);

	memset(signature, 0, sizeof(*signature));

	for (u32 i = 0; i < ports; i++)
		order[i] = i;

	for (u32 a = 1; a < ports; a++)
	{
		for (u32 b = a; b > 0 && body->input_widths[order[b - 1]] < body->input_widths[order[b]]; b--)
		{
			u32 t = order[b - 1];

			order[b - 1] = order[b];
			order[b]     = t;
		}
	}

	u32 group_start[EE_NET_MAX_INPUTS];
	u32 group_size[EE_NET_MAX_INPUTS];
	u32 groups = 0;

	for (u32 i = 0; i < ports;)
	{
		u32 j = i;

		while (j < ports && body->input_widths[order[j]] == body->input_widths[order[i]])
			j++;

		group_start[groups] = i;
		group_size[groups]  = j - i;
		groups++;
		i = j;
	}

	u64* patterns  = (u64*)malloc((size_t)(bits > 0 ? bits : 1) * words * sizeof(u64));
	u64* truth     = (u64*)malloc((size_t)obits * words * sizeof(u64));
	u64* work      = (u64*)malloc((size_t)obits * words * sizeof(u64));
	u64* candidate = (u64*)malloc((size_t)obits * words * sizeof(u64));

	SignatureSearch search = { body, words, obits, (u64*)malloc((size_t)obits * words * sizeof(u64)), (u64*)malloc((size_t)obits * words * sizeof(u64)), false };

	assert(patterns != NULL && truth != NULL && work != NULL && candidate != NULL && search.sorted != NULL && search.best != NULL);

	for (u32 k = 0; k < bits; k++)
		ee_pattern_column(k, bits, patterns + (size_t)k * words);

	u32 current[EE_NET_MAX_INPUTS];
	u32 tried = 0;

	for (u32 i = 0; i < ports; i++)
		current[i] = order[i];

	for (;;)
	{
		const u64* in[EE_NET_MAX_INPUTS * EE_MAX_WIDTH];
		u64*       out[EE_NET_MAX_OUTPUT_BITS];
		u32        canonical_bit = 0;

		for (u32 j = 0; j < ports; j++)
		{
			base[current[j]]  = canonical_bit;
			canonical_bit    += body->input_widths[current[j]];
		}

		u32 bit = 0;

		for (u32 i = 0; i < ports; i++)
			for (u32 b = 0; b < body->input_widths[i]; b++)
				in[bit++] = patterns + (size_t)(base[i] + b) * words;

		for (u32 j = 0; j < obits; j++)
			out[j] = truth + (size_t)j * words;

		ee_net_eval(body, library, in, words, out);
		ee_signature_polarities(&search, truth, work, candidate, patterns, base, bits, current, signature);

		tried++;

		bool advanced = false;

		for (u32 g = 0; g < groups && !advanced && tried < EE_MAX_PERMUTATIONS; g++)
		{
			if (group_size[g] > 6)
				continue;

			if (ee_next_permutation(current + group_start[g], group_size[g]))
				advanced = true;
			else
			{
				for (u32 a = group_start[g], b = group_start[g] + group_size[g] - 1; a < b; a++, b--)
				{
					u32 t = current[a];

					current[a] = current[b];
					current[b] = t;
				}
			}
		}

		if (!advanced)
			break;
	}

	u64 key = 0xCBF29CE484222325ULL;

	key = ee_hash(key, ports);

	for (u32 j = 0; j < ports; j++)
		key = ee_hash(key, body->input_widths[signature->input_order[j]]);

	key = ee_hash(key, body->output_port_count);

	for (u32 p = 0; p < body->output_port_count; p++)
		key = ee_hash(key, body->output_widths[signature->output_order[p]]);

	for (u32 i = 0; i < obits * words; i++)
		key = ee_hash(key, search.best[i]);

	signature->key = key;

	free(patterns);
	free(truth);
	free(work);
	free(candidate);
	free(search.sorted);
	free(search.best);
}

static void ee_net_reorder(Netlist* net, const Signature* signature)
{
	static Netlist out;

	u8  input_widths[EE_NET_MAX_INPUTS];
	u8  output_widths[EE_NET_MAX_OUTPUT_PORTS];
	u32 position[EE_NET_MAX_INPUTS];

	for (u32 j = 0; j < net->input_count; j++)
	{
		input_widths[j]                     = net->input_widths[signature->input_order[j]];
		position[signature->input_order[j]] = j;
	}

	for (u32 p = 0; p < net->output_port_count; p++)
		output_widths[p] = net->output_widths[signature->output_order[p]];

	ee_net_init(&out, net->input_count, input_widths, net->output_port_count, output_widths);

	out.node_count = net->node_count;

	for (u32 i = 0; i < net->node_count; i++)
	{
		out.nodes[i] = net->nodes[i];

		for (u32 k = 0; k < out.nodes[i].arity; k++)
		{
			Ref* ref = &out.nodes[i].inputs[k];

			if (ref->id != EE_REF_ZERO && ref->id < net->input_count)
				ref->id = (u16)position[ref->id];
		}
	}

	u32 cursor = 0;

	for (u32 p = 0; p < net->output_port_count; p++)
	{
		u32 port = signature->output_order[p];
		u32 base = ee_module_port_offset(net->output_widths, port);

		for (u32 b = 0; b < net->output_widths[port]; b++)
		{
			Ref ref = net->outputs[base + b];

			if (ref.id != EE_REF_ZERO && ref.id < net->input_count)
				ref.id = (u16)position[ref.id];

			out.outputs[cursor++] = ref;
		}
	}

	*net = out;
}

static bool ee_module_is_adder(const Module* module, u32* bits)
{
	if (module->input_count != 3 || module->output_count != 2)
		return false;

	u32 k = module->input_widths[0];

	if (module->input_widths[1] != k || module->input_widths[2] != 1 || module->output_widths[0] != k || module->output_widths[1] != 1)
		return false;

	if (module->input_bits > 12)
		return false;

	for (u32 row = 0; row < (1u << module->input_bits); row++)
	{
		u32 a   = row & ((1u << k) - 1);
		u32 b   = (row >> k) & ((1u << k) - 1);
		u32 c   = (row >> (2 * k)) & 1;
		u32 sum = a + b + c;

		for (u32 j = 0; j <= k; j++)
		{
			u64 word = module->truth[(size_t)j * module->words + (row >> 6)];

			if (((word >> (row & 63)) & 1) != ((sum >> j) & 1))
				return false;
		}
	}

	*bits = k;

	return true;
}

static void ee_module_name(Module* module, u32 index)
{
	static const struct { u32 bits; u64 truth; const char* name; } known[] =
	{
		{ 1, 0x01, "NOT"  }, { 2, 0x01, "NOR"  }, { 2, 0x02, "ANDN" }, { 2, 0x06, "XOR"  },
		{ 2, 0x07, "NAND" }, { 2, 0x08, "AND"  }, { 2, 0x09, "XNOR" }, { 2, 0x0B, "ORN"  },
		{ 2, 0x0E, "OR"   }, { 3, 0x96, "XOR3" }, { 3, 0xE8, "MAJ3" }, { 3, 0x69, "XNOR3" },
	};

	u32 bits = 0;

	if (ee_module_is_adder(module, &bits))
	{
		if (bits == 1)
			snprintf(module->name, EE_NAME_LENGTH, "FA");
		else
			snprintf(module->name, EE_NAME_LENGTH, "ADD%u", bits);

		return;
	}

	if (module->output_bits == 1 && module->input_bits <= 3)
	{
		for (u32 i = 0; i < sizeof(known) / sizeof(known[0]); i++)
		{
			if (known[i].bits == module->input_bits && known[i].truth == module->truth[0])
			{
				snprintf(module->name, EE_NAME_LENGTH, "%s", known[i].name);
				return;
			}
		}
	}

	snprintf(module->name, EE_NAME_LENGTH, "M%u_%ux%u_%04llX", index, module->input_bits, module->output_bits, (unsigned long long)(module->key & 0xFFFF));
}

static void ee_module_finalize(Library* library, u32 index)
{
	Module* module = &library->modules[index];
	u32     level  = 0;

	assert(index > EE_GATE);

	module->input_count  = module->body.input_count;
	module->output_count = module->body.output_port_count;
	module->input_bits   = ee_net_input_bits(&module->body);
	module->output_bits  = module->body.output_count;
	module->words        = ee_words_for_bits(module->input_bits);
	module->cost         = ee_net_cost(&module->body, library);

	assert(module->input_count  <= EE_NODE_ARITY);
	assert(module->output_count <= EE_MAX_PORTS);
	assert(module->input_bits   <= EE_MAX_MODULE_BITS);

	for (u32 k = 0; k < module->input_count; k++)
		module->input_widths[k] = module->body.input_widths[k];

	for (u32 p = 0; p < module->output_count; p++)
		module->output_widths[p] = module->body.output_widths[p];

	ee_port_fit_build(&module->fit, module->output_count, module->output_widths);

	for (u32 i = 0; i < module->body.node_count; i++)
	{
		u32 child = module->body.nodes[i].function;

		assert(child < index);

		level = library->modules[child].level > level ? library->modules[child].level : level;
	}

	module->level = level + 1;

	free(module->truth);

	module->truth = (u64*)malloc((size_t)module->output_bits * module->words * sizeof(u64));

	assert(module->truth != NULL);

	ee_net_truth(&module->body, library, module->truth);

	ee_signature(&module->body, library, &module->signature);

	module->key = module->signature.key;
}

static bool ee_module_same(const Module* a, const Module* b)
{
	if (a->key != b->key || a->input_count != b->input_count || a->output_count != b->output_count || a->words != b->words || a->output_bits != b->output_bits)
		return false;

	if (memcmp(a->input_widths, b->input_widths, a->input_count) != 0 || memcmp(a->output_widths, b->output_widths, a->output_count) != 0)
		return false;

	return memcmp(a->truth, b->truth, (size_t)a->output_bits * a->words * sizeof(u64)) == 0;
}

static s32 ee_library_find_same(const Library* library, const Module* module)
{
	for (u32 i = 1; i < library->count; i++)
		if (&library->modules[i] != module && ee_module_same(&library->modules[i], module))
			return (s32)i;

	return -1;
}

static s32 ee_library_find(const Library* library, u64 key)
{
	for (u32 i = 0; i < library->count; i++)
		if (i != EE_GATE && library->modules[i].key == key)
			return (s32)i;

	return -1;
}

static u32 ee_library_add(Library* library, const Netlist* body)
{
	assert(library->count < EE_MAX_MODULES);

	u32     index  = library->count++;
	Module* module = &library->modules[index];

	memset(module, 0, sizeof(Module));

	module->body = *body;

	ee_module_finalize(library, index);
	ee_module_name(module, index);

	return index;
}

static void ee_library_add_wire(Library* library, Netlist* body, const char* name)
{
	if (library->count >= EE_MAX_MODULES)
		return;

	for (u32 i = 1; i < library->count; i++)
		if (strcmp(library->modules[i].name, name) == 0)
			return;

	u32 index = ee_library_add(library, body);

	snprintf(library->modules[index].name, EE_NAME_LENGTH, "%s", name);

	library->modules[index].pinned = true;
}

static Ref ee_gate_and(Netlist* body, Ref a, Ref b)
{
	Ref inputs[2] = { a, b };

	return ee_ref(ee_net_add(body, EE_GATE, 2, inputs), 0, 0);
}

static void ee_library_add_gates(Library* library)
{
	Netlist* body = (Netlist*)malloc(sizeof(Netlist));
	char     name[EE_NAME_LENGTH];

	assert(body != NULL);

	if (!EE_COST_AIG)
	{
		free(body);
		return;
	}

	for (u32 n = 2; n <= 4; n++)
	{
		u8 inputs[4]  = { 1, 1, 1, 1 };
		u8 outputs[1] = { 1 };

		for (u32 inverted = 0; inverted < 2; inverted++)
		{
			ee_net_init(body, n, inputs, 1, outputs);

			Ref acc = ee_ref_flip(ee_ref(0, 0, 0), inverted);

			for (u32 k = 1; k < n; k++)
				acc = ee_gate_and(body, acc, ee_ref_flip(ee_ref(k, 0, 0), inverted));

			body->outputs[0] = ee_ref_flip(acc, inverted);

			snprintf(name, sizeof(name), "%s%u", inverted ? "R_OR" : "R_AND", n);
			ee_library_add_wire(library, body, name);
		}
	}

	for (u32 width = 2; width <= 8; width *= 2)
	{
		u8 inputs[2]  = { (u8)width, (u8)width };
		u8 outputs[1] = { (u8)width };

		for (u32 inverted = 0; inverted < 2; inverted++)
		{
			ee_net_init(body, 2, inputs, 1, outputs);

			for (u32 b = 0; b < width; b++)
				body->outputs[b] = ee_ref_flip(ee_gate_and(body, ee_ref_flip(ee_ref(0, 0, b), inverted), ee_ref_flip(ee_ref(1, 0, b), inverted)), inverted);

			snprintf(name, sizeof(name), "%s%u", inverted ? "OR" : "AND", width);
			ee_library_add_wire(library, body, name);
		}
	}

	for (u32 width = 2; width <= 4; width *= 2)
	{
		u8 inputs[2]  = { (u8)width, 1 };
		u8 outputs[1] = { (u8)width };

		ee_net_init(body, 2, inputs, 1, outputs);

		for (u32 b = 0; b < width; b++)
			body->outputs[b] = ee_gate_and(body, ee_ref(0, 0, b), ee_ref(1, 0, 0));

		snprintf(name, sizeof(name), "MASK%u", width);
		ee_library_add_wire(library, body, name);
	}

	free(body);
}

static void ee_library_add_wires(Library* library)
{
	Netlist* body = (Netlist*)malloc(sizeof(Netlist));
	char     name[EE_NAME_LENGTH];
	u32      cats[5][2] = { { 1, 1 }, { 2, 2 }, { 4, 4 }, { 1, 3 }, { 3, 1 } };

	assert(body != NULL);

	for (u32 c = 0; c < 5; c++)
	{
		u8 inputs[2]  = { (u8)cats[c][0], (u8)cats[c][1] };
		u8 outputs[1] = { (u8)(cats[c][0] + cats[c][1]) };

		ee_net_init(body, 2, inputs, 1, outputs);

		for (u32 b = 0; b < outputs[0]; b++)
			body->outputs[b] = ee_ref(b < cats[c][0] ? 0 : 1, 0, b < cats[c][0] ? b : b - cats[c][0]);

		if (cats[c][0] == cats[c][1])
			snprintf(name, sizeof(name), "CAT%u", cats[c][0]);
		else
			snprintf(name, sizeof(name), "CAT%u_%u", cats[c][0], cats[c][1]);

		ee_library_add_wire(library, body, name);
	}

	for (u32 width = 4; width <= 8; width *= 2)
	{
		u8 inputs[1]  = { (u8)width };
		u8 outputs[1] = { (u8)width };

		for (u32 k = 1; k < width; k *= 2)
		{
			for (u32 right = 0; right < 2; right++)
			{
				ee_net_init(body, 1, inputs, 1, outputs);

				for (u32 b = 0; b < width; b++)
				{
					s32 source = right ? (s32)(b + k) : (s32)b - (s32)k;

					body->outputs[b] = source >= 0 && source < (s32)width ? ee_ref(0, 0, (u32)source) : ee_ref(EE_REF_ZERO, 0, 0);
				}

				snprintf(name, sizeof(name), "%s%u_%u", right ? "SHR" : "SHL", k, width);
				ee_library_add_wire(library, body, name);
			}
		}

		ee_net_init(body, 1, inputs, 1, outputs);

		for (u32 b = 0; b < width; b++)
			body->outputs[b] = ee_ref(0, 0, width - 1 - b);

		snprintf(name, sizeof(name), "REV%u", width);
		ee_library_add_wire(library, body, name);

		ee_net_init(body, 1, inputs, 1, outputs);

		for (u32 b = 0; b < width; b++)
			body->outputs[b] = ee_ref(0, 0, (b + width / 2) % width);

		snprintf(name, sizeof(name), "SWAP%u", width);
		ee_library_add_wire(library, body, name);
	}

	for (u32 width = 2; width <= 8; width *= 2)
	{
		u8 one[1]  = { 1 };
		u8 bus[1]  = { (u8)width };

		ee_net_init(body, 1, one, 1, bus);

		for (u32 b = 0; b < width; b++)
			body->outputs[b] = ee_ref(0, 0, 0);

		snprintf(name, sizeof(name), "BC%u", width);
		ee_library_add_wire(library, body, name);

		if (!EE_COST_AIG)
			continue;

		ee_net_init(body, 1, bus, 1, bus);

		for (u32 b = 0; b < width; b++)
			body->outputs[b] = ee_ref_flip(ee_ref(0, 0, b), 1);

		snprintf(name, sizeof(name), "NOT%u", width);
		ee_library_add_wire(library, body, name);
	}

	for (u32 width = 2; EE_COST_AIG && width <= 4; width += 2)
	{
		u8 inputs[3]  = { (u8)width, (u8)width, 1 };
		u8 outputs[1] = { (u8)width };

		ee_net_init(body, 3, inputs, 1, outputs);

		for (u32 b = 0; b < width; b++)
		{
			Ref low[2]  = { ee_ref(0, 0, b), ee_ref_flip(ee_ref(2, 0, 0), 1) };
			Ref high[2] = { ee_ref(1, 0, b), ee_ref(2, 0, 0) };
			u32 g1      = ee_net_add(body, EE_GATE, 2, low);
			u32 g2      = ee_net_add(body, EE_GATE, 2, high);
			Ref join[2] = { ee_ref_flip(ee_ref(g1, 0, 0), 1), ee_ref_flip(ee_ref(g2, 0, 0), 1) };
			u32 g3      = ee_net_add(body, EE_GATE, 2, join);

			body->outputs[b] = ee_ref_flip(ee_ref(g3, 0, 0), 1);
		}

		snprintf(name, sizeof(name), "MUXB%u", width);
		ee_library_add_wire(library, body, name);
	}

	for (u32 width = 2; EE_COST_AIG && width <= 3; width++)
	{
		u8  inputs[5]  = { (u8)width, (u8)width, (u8)width, (u8)width, 2 };
		u8  outputs[1] = { (u8)width };
		u32 select[4];

		ee_net_init(body, 5, inputs, 1, outputs);

		for (u32 k = 0; k < 4; k++)
		{
			Ref pair[2] = { ee_ref_flip(ee_ref(4, 0, 0), (k & 1) ^ 1), ee_ref_flip(ee_ref(4, 0, 1), ((k >> 1) & 1) ^ 1) };

			select[k] = ee_net_add(body, EE_GATE, 2, pair);
		}

		for (u32 b = 0; b < width; b++)
		{
			u32 pick[4];

			for (u32 k = 0; k < 4; k++)
			{
				Ref pair[2] = { ee_ref(k, 0, b), ee_ref(select[k], 0, 0) };

				pick[k] = ee_net_add(body, EE_GATE, 2, pair);
			}

			Ref left[2]  = { ee_ref_flip(ee_ref(pick[0], 0, 0), 1), ee_ref_flip(ee_ref(pick[1], 0, 0), 1) };
			u32 low      = ee_net_add(body, EE_GATE, 2, left);
			Ref right[2] = { ee_ref_flip(ee_ref(pick[2], 0, 0), 1), ee_ref_flip(ee_ref(pick[3], 0, 0), 1) };
			u32 high     = ee_net_add(body, EE_GATE, 2, right);
			Ref join[2]  = { ee_ref(low, 0, 0), ee_ref(high, 0, 0) };
			u32 none     = ee_net_add(body, EE_GATE, 2, join);

			body->outputs[b] = ee_ref_flip(ee_ref(none, 0, 0), 1);
		}

		snprintf(name, sizeof(name), "MUX4B%u", width);
		ee_library_add_wire(library, body, name);
	}

	free(body);
}

static void ee_library_print(const Library* library)
{
	printf("library:");

	for (u32 i = 0; i < library->count; i++)
	{
		const Module* module = &library->modules[i];

		printf(" %s[%u>%u L%u %uN]", module->name, module->input_bits, module->output_bits, module->level, module->cost);
	}

	printf("\n");
}

typedef struct BitMap
{
	u32  base[EE_NET_MAX_INPUTS + EE_NET_CAPACITY + 1];
	Ref* bits;
} BitMap;

static Ref ee_port_ref(const Ref* bits, u32 width, bool* ok)
{
	if (bits[0].id == EE_REF_ZERO)
	{
		for (u32 b = 1; b < width; b++)
			if (bits[b].id != EE_REF_ZERO)
				*ok = false;

		return bits[0];
	}

	for (u32 b = 1; b < width; b++)
		if (bits[b].id != bits[0].id || bits[b].port != bits[0].port || bits[b].offset != bits[0].offset + b || bits[b].inverted || bits[0].inverted)
			*ok = false;

	return bits[0];
}

static void ee_expand(Netlist* dst, const Library* library, const Netlist* body, const Ref* inputs, Ref* outputs, s32 only, bool* ok);

static void ee_emit(Netlist* dst, const Library* library, u32 function, const Ref* inputs, Ref* outputs, s32 only, bool* ok)
{
	const Module* module = &library->modules[function];

	if (function != EE_GATE && (only < 0 || (u32)only == function))
	{
		ee_expand(dst, library, &module->body, inputs, outputs, only < 0 ? -1 : (s32)EE_MAX_MODULES, ok);
		return;
	}

	if (dst->node_count >= EE_NET_CAPACITY)
	{
		*ok = false;

		for (u32 j = 0; j < module->output_bits; j++)
			outputs[j] = ee_ref(EE_REF_ZERO, 0, 0);

		return;
	}

	Ref ports[EE_NODE_ARITY];

	for (u32 k = 0, bit = 0; k < module->input_count; bit += module->input_widths[k], k++)
		ports[k] = ee_port_ref(inputs + bit, module->input_widths[k], ok);

	u32 id = ee_net_add(dst, function, module->input_count, ports);

	for (u32 p = 0, out = 0; p < module->output_count; p++)
		for (u32 b = 0; b < module->output_widths[p]; b++)
			outputs[out++] = ee_ref(id, p, b);
}

static Ref ee_map_bit(const Netlist* body, const Library* library, const u32* base, const Ref* map, Ref ref, u32 bit)
{
	if (ref.id == EE_REF_ZERO)
		return ref;

	u32 offset = ref.offset + bit;

	if (ref.id >= body->input_count)
		offset += ee_module_port_offset(library->modules[body->nodes[ref.id - body->input_count].function].output_widths, ref.port);

	return ee_ref_flip(map[base[ref.id] + offset], ref.inverted);
}

static void ee_expand(Netlist* dst, const Library* library, const Netlist* body, const Ref* inputs, Ref* outputs, s32 only, bool* ok)
{
	u32  total = 0;
	u32  base[EE_NET_MAX_INPUTS + EE_NET_CAPACITY + 1];
	Ref* map;

	for (u32 i = 0; i < body->input_count; i++)
	{
		base[i]  = total;
		total   += body->input_widths[i];
	}

	for (u32 i = 0; i < body->node_count; i++)
	{
		base[body->input_count + i]  = total;
		total                       += library->modules[body->nodes[i].function].output_bits;
	}

	map = (Ref*)malloc((size_t)(total > 0 ? total : 1) * sizeof(Ref));

	assert(map != NULL);

	for (u32 b = 0; b < ee_net_input_bits(body); b++)
		map[b] = inputs[b];

	for (u32 i = 0; i < body->node_count && *ok; i++)
	{
		const NetNode* node  = &body->nodes[i];
		const Module*  child = &library->modules[node->function];
		Ref            child_inputs[EE_MAX_MODULE_BITS];
		u32            bit = 0;

		for (u32 k = 0; k < node->arity; k++)
			for (u32 b = 0; b < child->input_widths[k]; b++)
				child_inputs[bit++] = ee_map_bit(body, library, base, map, node->inputs[k], b);

		ee_emit(dst, library, node->function, child_inputs, map + base[body->input_count + i], only, ok);
	}

	for (u32 j = 0; j < body->output_count && *ok; j++)
		outputs[j] = ee_map_bit(body, library, base, map, body->outputs[j], 0);

	free(map);
}

static bool ee_net_inline(Netlist* dst, const Netlist* src, const Library* library, s32 only)
{
	Ref  inputs[EE_NET_MAX_INPUTS * EE_MAX_WIDTH];
	bool ok = true;

	ee_net_init(dst, src->input_count, src->input_widths, src->output_port_count, src->output_widths);

	for (u32 i = 0, bit = 0; i < src->input_count; i++)
		for (u32 b = 0; b < src->input_widths[i]; b++)
			inputs[bit++] = ee_ref(i, 0, b);

	ee_expand(dst, library, src, inputs, dst->outputs, only, &ok);

	if (ok)
		ee_net_compact(dst);

	return ok;
}

static Ref ee_resolve(const Library* library, const Genome* genome, u32 input_count, const u8* input_widths, Ref gene, u32 width)
{
	u32 ports = 1;
	u8  widths[EE_MAX_PORTS];

	if (gene.id == EE_REF_ZERO)
		return ee_ref_flip(ee_ref(EE_REF_ZERO, 0, 0), width == 1 ? gene.inverted : 0);

	if (EE_PORT_BUCKETS && gene.id >= input_count)
	{
		const Module* module = &library->modules[genome->nodes[gene.id - input_count].function_index];

		return ee_port_fit_pick(&module->fit, module->output_widths, gene, width);
	}

	if (gene.id < input_count)
		widths[0] = input_widths[gene.id];
	else
	{
		const Module* module = &library->modules[genome->nodes[gene.id - input_count].function_index];

		ports = module->output_count;

		for (u32 p = 0; p < ports; p++)
			widths[p] = module->output_widths[p];
	}

	for (u32 i = 0; i < ports; i++)
	{
		u32 port = (gene.port + i) % ports;

		if (widths[port] >= width)
			return ee_ref_flip(ee_ref(gene.id, port, gene.offset % (widths[port] - width + 1)), width == 1 ? gene.inverted : 0);
	}

	return ee_ref(EE_REF_ZERO, 0, 0);
}

static void ee_net_from_genome(Netlist* net, const Genome* genome, const u8* active, u32 input_count, const u8* input_widths, u32 node_count, u32 output_port_count, const u8* output_widths, const Library* library)
{
	u32* remap = (u32*)malloc((input_count + node_count) * sizeof(u32));

	assert(remap != NULL);

	ee_net_init(net, input_count, input_widths, output_port_count, output_widths);

	for (u32 k = 0; k < input_count; k++)
		remap[k] = k;

	for (u32 i = 0; i < node_count; i++)
	{
		if (!active[i])
			continue;

		const Node*   node   = &genome->nodes[i];
		const Module* module = &library->modules[node->function_index];
		Ref           inputs[EE_NODE_ARITY];

		for (u32 k = 0; k < module->input_count; k++)
		{
			Ref ref = ee_resolve(library, genome, input_count, input_widths, node->inputs[k], module->input_widths[k]);

			if (ref.id != EE_REF_ZERO)
				ref.id = (u16)remap[ref.id];

			inputs[k] = ref;
		}

		remap[input_count + i] = ee_net_add(net, node->function_index, module->input_count, inputs);
	}

	for (u32 j = 0; j < net->output_count; j++)
	{
		Ref ref = ee_resolve(library, genome, input_count, input_widths, genome->outputs[j], 1);

		if (ref.id != EE_REF_ZERO)
			ref.id = (u16)remap[ref.id];

		net->outputs[j] = ref;
	}

	free(remap);
}

static Ref ee_port_fit_encode(const Library* library, const Netlist* net, Ref ref, u32 width)
{
	if (!EE_PORT_BUCKETS || ref.id == EE_REF_ZERO || ref.id < net->input_count)
		return ref;

	const PortFit* fit = &library->modules[net->nodes[ref.id - net->input_count].function].fit;

	for (u32 i = 0; i < fit->count[width]; i++)
	{
		if (fit->ports[width][i] == ref.port)
		{
			ref.port = (u8)i;
			return ref;
		}
	}

	assert(false);

	return ref;
}

static void ee_net_to_genome(const Netlist* net, const Library* library, Genome* genome, u32 node_count, u32 first, u32 allowed, u64* rng)
{
	u32 input_count = net->input_count;

	assert(net->node_count <= node_count);

	for (u32 i = 0; i < node_count; i++)
	{
		Node* node = &genome->nodes[i];

		ee_genome_randomize_node(node, input_count + i, first, allowed, rng);

		if (i >= net->node_count)
			continue;

		const NetNode* source = &net->nodes[i];

		assert(source->function < allowed);

		node->function_index = source->function;

		for (u32 k = 0; k < source->arity; k++)
			node->inputs[k] = ee_port_fit_encode(library, net, source->inputs[k], library->modules[source->function].input_widths[k]);
	}

	for (u32 j = 0; j < net->output_count; j++)
		genome->outputs[j] = ee_port_fit_encode(library, net, net->outputs[j], 1);
}

#endif // EE_LIBRARY_H
