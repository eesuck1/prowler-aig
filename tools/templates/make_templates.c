#include "stdio.h"
#include "../../include/ee_nodes.h"
#include "../../include/ee_netlist.h"
#include "../../include/ee_library.h"
#include "../../include/ee_store.h"

#define EE_TEMPLATE_SOURCE "assets/library/best.lib"
#define EE_TEMPLATE_TARGET "assets/library/templates.lib"
#define EE_TEMPLATE_MAX    (64)

typedef enum TemplateKind
{
	EE_TREE_AND,
	EE_TREE_OR,
	EE_TREE_XOR,
	EE_LAYER_CS,
	EE_CHAIN_ADD,
	EE_CHAIN_GE,
	EE_MUXTREE,
	EE_COUNT
} TemplateKind;

typedef struct Template
{
	TemplateKind kind;
	u32          size;
	char         name[EE_NAME_LENGTH];
} Template;

static Ref ee_not(Ref a)
{
	return ee_ref_flip(a, 1);
}

static Ref ee_or(Netlist* body, Ref a, Ref b)
{
	return ee_not(ee_gate_and(body, ee_not(a), ee_not(b)));
}

static Ref ee_xor(Netlist* body, Ref a, Ref b)
{
	Ref both = ee_gate_and(body, a, b);
	Ref none = ee_gate_and(body, ee_not(a), ee_not(b));

	return ee_gate_and(body, ee_not(both), ee_not(none));
}

static Ref ee_majority(Netlist* body, Ref a, Ref b, Ref c)
{
	Ref both   = ee_gate_and(body, a, b);
	Ref either = ee_or(body, a, b);

	return ee_or(body, both, ee_gate_and(body, c, either));
}

static Ref ee_mux(Netlist* body, Ref select, Ref low, Ref high)
{
	return ee_or(body, ee_gate_and(body, ee_not(select), low), ee_gate_and(body, select, high));
}

static void ee_half_add(Netlist* body, Ref a, Ref b, Ref* sum, Ref* carry)
{
	Ref both = ee_gate_and(body, a, b);
	Ref none = ee_gate_and(body, ee_not(a), ee_not(b));

	*sum   = ee_gate_and(body, ee_not(both), ee_not(none));
	*carry = both;
}

static void ee_full_add(Netlist* body, Ref a, Ref b, Ref c, Ref* sum, Ref* carry)
{
	Ref both = ee_gate_and(body, a, b);
	Ref none = ee_gate_and(body, ee_not(a), ee_not(b));
	Ref half = ee_gate_and(body, ee_not(both), ee_not(none));
	Ref high = ee_gate_and(body, half, c);
	Ref low  = ee_gate_and(body, ee_not(half), ee_not(c));

	*sum   = ee_gate_and(body, ee_not(high), ee_not(low));
	*carry = ee_or(body, both, high);
}

static u32 ee_count_width(u32 k)
{
	u32 width = 0;

	while ((1u << width) <= k)
		width++;

	return width;
}

static void ee_build_tree(Netlist* body, TemplateKind kind, u32 k)
{
	u8  inputs[EE_NODE_ARITY];
	u8  outputs[1] = { 1 };
	Ref level[EE_NODE_ARITY];
	u32 count      = k;

	for (u32 i = 0; i < k; i++)
		inputs[i] = 1;

	ee_net_init(body, k, inputs, 1, outputs);

	for (u32 i = 0; i < k; i++)
		level[i] = ee_ref(i, 0, 0);

	while (count > 1)
	{
		u32 next = 0;

		for (u32 i = 0; i + 1 < count; i += 2)
		{
			if (kind == EE_TREE_AND)
				level[next++] = ee_gate_and(body, level[i], level[i + 1]);
			else if (kind == EE_TREE_OR)
				level[next++] = ee_or(body, level[i], level[i + 1]);
			else
				level[next++] = ee_xor(body, level[i], level[i + 1]);
		}

		if (count & 1)
			level[next++] = level[count - 1];

		count = next;
	}

	body->outputs[0] = level[0];
}

static void ee_build_layer(Netlist* body, u32 k)
{
	u8 inputs[2]  = { (u8)k, (u8)k };
	u8 outputs[2] = { (u8)k, (u8)k };

	ee_net_init(body, 2, inputs, 2, outputs);

	for (u32 b = 0; b < k; b++)
	{
		body->outputs[b]     = ee_or(body, ee_ref(0, 0, b), ee_ref(1, 0, b));
		body->outputs[k + b] = ee_gate_and(body, ee_ref(0, 0, b), ee_ref(1, 0, b));
	}
}

static void ee_build_add(Netlist* body, u32 n)
{
	u8  inputs[2]  = { (u8)n, (u8)n };
	u8  outputs[2] = { (u8)n, 1 };
	Ref carry;

	ee_net_init(body, 2, inputs, 2, outputs);

	ee_half_add(body, ee_ref(0, 0, 0), ee_ref(1, 0, 0), &body->outputs[0], &carry);

	for (u32 b = 1; b < n; b++)
		ee_full_add(body, ee_ref(0, 0, b), ee_ref(1, 0, b), carry, &body->outputs[b], &carry);

	body->outputs[n] = carry;
}

static void ee_build_ge(Netlist* body, u32 n)
{
	u8 inputs[2]  = { (u8)n, (u8)n };
	u8 outputs[1] = { 1 };

	ee_net_init(body, 2, inputs, 1, outputs);

	Ref ge = ee_or(body, ee_ref(0, 0, 0), ee_not(ee_ref(1, 0, 0)));

	for (u32 b = 1; b < n; b++)
		ge = ee_majority(body, ee_ref(0, 0, b), ee_not(ee_ref(1, 0, b)), ge);

	body->outputs[0] = ge;
}

static void ee_build_mux(Netlist* body, u32 s)
{
	u8  inputs[2]  = { (u8)s, (u8)(1u << s) };
	u8  outputs[1] = { 1 };
	Ref level[1u << 3];
	u32 count      = 1u << s;

	ee_net_init(body, 2, inputs, 1, outputs);

	for (u32 i = 0; i < count; i++)
		level[i] = ee_ref(1, 0, i);

	for (u32 j = 0; j < s; j++)
	{
		for (u32 i = 0; 2 * i < count; i++)
			level[i] = ee_mux(body, ee_ref(0, 0, j), level[2 * i], level[2 * i + 1]);

		count /= 2;
	}

	body->outputs[0] = level[0];
}

static void ee_build_count(Netlist* body, u32 k)
{
	u8  inputs[EE_NODE_ARITY];
	u32 width      = ee_count_width(k);
	u8  outputs[1] = { (u8)width };
	Ref column[4][EE_NODE_ARITY];
	u32 count[4]   = { 0 };

	for (u32 i = 0; i < k; i++)
		inputs[i] = 1;

	ee_net_init(body, k, inputs, 1, outputs);

	for (u32 i = 0; i < k; i++)
		column[0][count[0]++] = ee_ref(i, 0, 0);

	for (u32 w = 0; w < width; w++)
	{
		while (count[w] >= 3)
		{
			Ref sum;
			Ref carry;

			ee_full_add(body, column[w][count[w] - 3], column[w][count[w] - 2], column[w][count[w] - 1], &sum, &carry);

			count[w] -= 3;

			column[w][count[w]++]         = sum;
			column[w + 1][count[w + 1]++] = carry;
		}

		if (count[w] == 2)
		{
			Ref sum;
			Ref carry;

			ee_half_add(body, column[w][0], column[w][1], &sum, &carry);

			count[w] = 1;

			column[w][0]                  = sum;
			column[w + 1][count[w + 1]++] = carry;
		}

		body->outputs[w] = count[w] == 1 ? column[w][0] : ee_ref(EE_REF_ZERO, 0, 0);
	}
}

static void ee_template_build(Netlist* body, const Template* t)
{
	if (t->kind == EE_TREE_AND || t->kind == EE_TREE_OR || t->kind == EE_TREE_XOR)
		ee_build_tree(body, t->kind, t->size);
	else if (t->kind == EE_LAYER_CS)
		ee_build_layer(body, t->size);
	else if (t->kind == EE_CHAIN_ADD)
		ee_build_add(body, t->size);
	else if (t->kind == EE_CHAIN_GE)
		ee_build_ge(body, t->size);
	else if (t->kind == EE_MUXTREE)
		ee_build_mux(body, t->size);
	else
		ee_build_count(body, t->size);
}

static u32 ee_popcount(u32 value)
{
	u32 count = 0;

	for (; value != 0; value &= value - 1)
		count++;

	return count;
}

static u32 ee_template_expect(const Template* t, u32 row)
{
	u32 k    = t->size;
	u32 mask = (1u << k) - 1;
	u32 a    = row & mask;
	u32 b    = (row >> k) & mask;

	if (t->kind == EE_TREE_AND)
		return a == mask;

	if (t->kind == EE_TREE_OR)
		return a != 0;

	if (t->kind == EE_TREE_XOR)
		return ee_popcount(a) & 1;

	if (t->kind == EE_LAYER_CS)
		return (a | b) | ((a & b) << k);

	if (t->kind == EE_CHAIN_ADD)
		return a + b;

	if (t->kind == EE_CHAIN_GE)
		return a >= b;

	if (t->kind == EE_MUXTREE)
		return (row >> (k + a)) & 1;

	return ee_popcount(a);
}

static u32 ee_template_cost(const Template* t)
{
	u32 k = t->size;

	if (t->kind == EE_TREE_AND || t->kind == EE_TREE_OR)
		return k - 1;

	if (t->kind == EE_TREE_XOR)
		return 3 * (k - 1);

	if (t->kind == EE_LAYER_CS)
		return 2 * k;

	if (t->kind == EE_CHAIN_ADD)
		return 3 + 7 * (k - 1);

	if (t->kind == EE_CHAIN_GE)
		return 1 + 4 * (k - 1);

	if (t->kind == EE_MUXTREE)
		return 3 * ((1u << k) - 1);

	u32 costs[8] = { 0, 0, 3, 7, 13, 17, 24, 28 };

	return costs[k];
}

static bool ee_template_check(const Module* module, const Template* t)
{
	for (u32 row = 0; row < (1u << module->input_bits); row++)
	{
		u32 expect = ee_template_expect(t, row);

		for (u32 j = 0; j < module->output_bits; j++)
		{
			u64 word = module->truth[(size_t)j * module->words + (row >> 6)];

			if (((word >> (row & 63)) & 1) != ((expect >> j) & 1))
				return false;
		}
	}

	return true;
}

static u32 ee_template_list(Template* list)
{
	static const char* trees[3] = { "TREE_AND", "TREE_OR", "TREE_XOR" };

	u32 count = 0;

	for (u32 kind = EE_TREE_AND; kind <= EE_TREE_XOR; kind++)
	{
		for (u32 k = 3; k <= 8; k++)
		{
			list[count].kind = (TemplateKind)kind;
			list[count].size = k;
			snprintf(list[count++].name, EE_NAME_LENGTH, "%s_%u", trees[kind], k);
		}
	}

	for (u32 k = 1; k <= 4; k++)
	{
		list[count].kind = EE_LAYER_CS;
		list[count].size = k;
		snprintf(list[count++].name, EE_NAME_LENGTH, "LAYER_CS_%u", k);
	}

	for (u32 n = 2; n <= 4; n++)
	{
		list[count].kind = EE_CHAIN_ADD;
		list[count].size = n;
		snprintf(list[count++].name, EE_NAME_LENGTH, "CHAIN_ADD_%u", n);
	}

	for (u32 n = 2; n <= 4; n++)
	{
		list[count].kind = EE_CHAIN_GE;
		list[count].size = n;
		snprintf(list[count++].name, EE_NAME_LENGTH, "CHAIN_GE_%u", n);
	}

	for (u32 s = 1; s <= 3; s++)
	{
		list[count].kind = EE_MUXTREE;
		list[count].size = s;
		snprintf(list[count++].name, EE_NAME_LENGTH, "MUXTREE_%u", s);
	}

	for (u32 k = 3; k <= 7; k++)
	{
		list[count].kind = EE_COUNT;
		list[count].size = k;
		snprintf(list[count++].name, EE_NAME_LENGTH, "COUNT_%u", k);
	}

	assert(count <= EE_TEMPLATE_MAX);

	return count;
}

int main(int argc, char** argv)
{
	static Template list[EE_TEMPLATE_MAX];
	static Library  library;
	static Library  reload;

	const char* source = argc > 1 ? argv[1] : EE_TEMPLATE_SOURCE;
	const char* target = argc > 2 ? argv[2] : EE_TEMPLATE_TARGET;
	Netlist*    body   = (Netlist*)malloc(sizeof(Netlist));
	u32         count  = ee_template_list(list);
	u32         added  = 0;
	u32         failed = 0;

	assert(body != NULL);

	library = ee_library_new();

	if (!ee_library_load(&library, source))
	{
		printf("cannot load %s\n", source);
		return 1;
	}

	printf("%s: %u modules\n\n", source, library.count);
	printf("%-12s %3s %3s %5s  %s\n", "name", "in", "out", "AND", "status");

	for (u32 i = 0; i < count; i++)
	{
		const Template* t = &list[i];

		if (library.count >= EE_MAX_MODULES - 1)
		{
			printf("%-12s library full\n", t->name);
			failed++;
			continue;
		}

		ee_template_build(body, t);

		u32     index   = ee_library_add(&library, body);
		Module* module  = &library.modules[index];
		bool    correct = ee_template_check(module, t);
		bool    cheap   = module->cost == ee_template_cost(t) && module->cost == body->node_count;
		s32     same    = ee_library_find_same(&library, module);

		failed += !correct || !cheap;

		printf("%-12s %3u %3u %5u  %s", t->name, module->input_bits, module->output_bits, module->cost, same >= 0 ? "duplicate of " : "added");

		if (same >= 0)
			printf("%s", library.modules[same].name);

		if (!correct)
			printf("  WRONG TRUTH");

		if (!cheap)
			printf("  UNEXPECTED COST %u", ee_template_cost(t));

		printf("\n");

		if (same >= 0 || !correct)
		{
			free(module->truth);

			module->truth = NULL;
			library.count--;
			continue;
		}

		snprintf(module->name, EE_NAME_LENGTH, "%s", t->name);
		added++;
	}

	printf("\nadded %u of %u templates, library %u modules\n", added, count, library.count);

	if (!ee_library_save(&library, target))
	{
		printf("cannot save %s\n", target);
		return 1;
	}

	reload = ee_library_new();

	if (!ee_library_load(&reload, target))
	{
		printf("cannot reload %s\n", target);
		return 1;
	}

	u32 checked = 0;

	for (u32 i = 0; i < count; i++)
	{
		s32 found = ee_library_find_name(&reload, list[i].name);

		if (found < 0)
			continue;

		bool ok = ee_template_check(&reload.modules[found], &list[i]);

		checked += ok;
		failed  += !ok;

		if (!ok)
			printf("reload: %s has a wrong truth table\n", list[i].name);
	}

	printf("saved %s: %u modules, %u templates verified after reload, %u failures\n", target, reload.count, checked, failed);

	ee_library_free(&reload);
	ee_library_free(&library);
	free(body);

	return failed == 0 ? 0 : 1;
}
