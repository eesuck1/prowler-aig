#ifndef EE_EVOLVE_H
#define EE_EVOLVE_H

#include "stdio.h"
#include "ee_nodes.h"
#include "ee_netlist.h"
#include "ee_library.h"

#ifdef _MSC_VER
#include "intrin.h"
#endif

#ifndef EE_TASK_MAX_BITS
#define EE_TASK_MAX_BITS    (14)
#endif
#define EE_SAMPLE_MAX_BITS  (64)
#define EE_GENES_PER_NODE   (1 + 3 * EE_NODE_ARITY)
#define EE_GENES_PER_OUTPUT (3)
#define EE_NODE_SLOT_BITS   (EE_MAX_MODULE_BITS)
#define EE_LAMBDA           (4)
#define EE_STEP_START       (0.25)
#ifndef EE_KICK_C
#define EE_KICK_C           (0.0)
#endif
#ifndef EE_DEBT_C
#define EE_DEBT_C           (8.0)
#endif
#ifndef EE_WEIGHT_STRICT
#define EE_WEIGHT_STRICT    (1)
#endif
#ifndef EE_STICKY_INPUTS
#define EE_STICKY_INPUTS    (1)
#endif
#ifndef EE_PORT_MUTATION_FIX
#define EE_PORT_MUTATION_FIX (1)
#endif
#ifndef EE_HONEST_COUNTERS
#define EE_HONEST_COUNTERS  (1)
#endif
#define EE_VIRGIN_PORT      (0xFF)
#define EE_KICK_ALPHA       (0.3)
#define EE_KICK_MIN         (50000)
#define EE_KICK_START       (100000)
#define EE_KICK_MAX         (200000)
#define EE_KICK_P0          (0.05)
#define EE_KICK_PMAX        (0.20)
#define EE_KICK_ISLANDS     (3)
#ifndef EE_FAST_GATES
#define EE_FAST_GATES       (1)
#endif
#ifndef EE_FAST_MUTATION
#define EE_FAST_MUTATION    (1)
#endif
#ifndef EE_FREE_COST
#define EE_FREE_COST        (1)
#endif
#ifndef EE_DEBT_MAX
#define EE_DEBT_MAX         (12)
#endif
#define EE_DEBT_OMEGA       (4)
#define EE_DEBT_START       (1)
#define EE_DEBT_STEP        (1)
#define EE_DEBT_THETA       (2000)
#define EE_DEBT_TERM        (50000)
#define EE_NOT_SOLVED       (~0ull)
#ifndef EE_DIRECTED
#define EE_DIRECTED         (1)
#endif
#ifndef EE_DIRECTED_RATE
#define EE_DIRECTED_RATE    (0.5)
#endif
#define EE_DIRECTED_SLICES  (6)
#ifndef EE_DIRECTED_ALL
#define EE_DIRECTED_ALL     (2)
#endif
#ifndef EE_RESUB_MUTATION
#define EE_RESUB_MUTATION   (1)
#endif
#ifndef EE_RESUB_RATE
#define EE_RESUB_RATE       (0.5)
#endif
#ifndef EE_RESUB_ALL
#define EE_RESUB_ALL        (2)
#endif
#define EE_SHRINK_LITERALS  (128)

typedef struct Task
{
	u32  input_count;
	u8   input_widths[EE_NET_MAX_INPUTS];
	u32  input_bits;
	u32  output_port_count;
	u8   output_widths[EE_NET_MAX_OUTPUT_PORTS];
	u32  output_bits;
	u32  rows;
	u32  words;
	u64  last_mask;
	u64* inputs;
	u64* targets;
} Task;

typedef struct Fitness
{
	u32 correct;
	u32 active_count;
	u32 cost;
} Fitness;

typedef struct Individual
{
	Genome  genome;
	u8*     active;
	Fitness fitness;
} Individual;

typedef struct Shape
{
	u32        input_count;
	u32        input_bits;
	u32        output_count;
	u32        output_bits;
	u32        cost;
	u8         input_widths[EE_NODE_ARITY];
	u8         output_widths[EE_MAX_PORTS];
	u8         output_offsets[EE_MAX_PORTS];
	const u64* truth;
	PortFit    fit;
} Shape;

typedef struct Edit
{
	u32 gene;
	u32 save;
	Ref old;
	Ref now;
} Edit;

typedef struct Journal
{
	u32   count;
	u32   capacity;
	Edit* edits;
	u32   saves;
	u32   save_capacity;
	Node* nodes;
} Journal;

static u32 ee_popcount_u64(u64 value)
{
#ifdef _MSC_VER
	return (u32)__popcnt64(value);
#else
	return (u32)__builtin_popcountll(value);
#endif
}

static u32 ee_rand_other(u64* rng, u32 range, u32 current)
{
	assert(range >= 2);
	assert(current < range);

	u32 value = ee_rand_below(rng, range - 1);

	return value >= current ? value + 1 : value;
}

static Task ee_task_shape(u32 input_count, const u8* input_widths, u32 output_port_count, const u8* output_widths)
{
	Task task = { 0 };

	task.input_count       = input_count;
	task.output_port_count = output_port_count;

	for (u32 i = 0; i < input_count; i++)
	{
		task.input_widths[i]  = input_widths[i];
		task.input_bits      += input_widths[i];
	}

	for (u32 j = 0; j < output_port_count; j++)
	{
		task.output_widths[j]  = output_widths[j];
		task.output_bits      += output_widths[j];
	}

	assert(task.input_bits  > 0 && task.input_bits <= EE_SAMPLE_MAX_BITS);
	assert(task.output_bits > 0 && task.output_bits <= EE_NET_MAX_OUTPUT_BITS);

	return task;
}

static Task ee_task_alloc(u32 input_count, const u8* input_widths, u32 output_port_count, const u8* output_widths)
{
	Task task = ee_task_shape(input_count, input_widths, output_port_count, output_widths);

	assert(task.input_bits <= EE_TASK_MAX_BITS);

	task.rows      = 1u << task.input_bits;
	task.words     = ee_words_for_bits(task.input_bits);
	task.last_mask = ee_row_mask(task.input_bits);
	task.inputs    = (u64*)calloc((size_t)task.input_bits * task.words, sizeof(u64));
	task.targets   = (u64*)calloc((size_t)task.output_bits * task.words, sizeof(u64));

	assert(task.inputs  != NULL);
	assert(task.targets != NULL);

	for (u32 k = 0; k < task.input_bits; k++)
		ee_pattern_column(k, task.input_bits, task.inputs + (size_t)k * task.words);

	return task;
}

static void ee_task_rows(Task* task, const u64* rows, u32 count)
{
	assert(count > 0 && count % 64 == 0);
	assert(count / 64 <= EE_MAX_WORDS);

	free(task->inputs);
	free(task->targets);

	task->rows      = count;
	task->words     = count / 64;
	task->last_mask = ~0ull;
	task->inputs    = (u64*)calloc((size_t)task->input_bits * task->words, sizeof(u64));
	task->targets   = (u64*)calloc((size_t)task->output_bits * task->words, sizeof(u64));

	assert(task->inputs  != NULL);
	assert(task->targets != NULL);

	for (u32 r = 0; r < count; r++)
		for (u32 k = 0; k < task->input_bits; k++)
			task->inputs[(size_t)k * task->words + (r >> 6)] |= ((rows[r] >> k) & 1) << (r & 63);
}

static Task ee_task_new(u32 input_count, const u8* input_widths, u32 output_port_count, const u8* output_widths, u64 (*truth)(u32 row))
{
	Task task = ee_task_alloc(input_count, input_widths, output_port_count, output_widths);

	assert(truth != NULL);

	for (u32 row = 0; row < task.rows; row++)
	{
		u64 outputs = truth(row);

		for (u32 j = 0; j < task.output_bits; j++)
			task.targets[(size_t)j * task.words + (row >> 6)] |= ((outputs >> j) & 1) << (row & 63);
	}

	return task;
}

static Task ee_task_from_module(const Module* module)
{
	Task task = ee_task_alloc(module->input_count, module->input_widths, module->output_count, module->output_widths);

	assert(task.words == module->words);

	memcpy(task.targets, module->truth, (size_t)module->output_bits * module->words * sizeof(u64));

	return task;
}

static void ee_task_free(Task* task)
{
	free(task->inputs);
	free(task->targets);

	task->inputs  = NULL;
	task->targets = NULL;
}

static Individual ee_individual_new(u32 node_count, u32 output_bits)
{
	Individual individual = { 0 };

	individual.genome = ee_genome_new(node_count, output_bits);
	individual.active = (u8*)calloc(node_count, sizeof(u8));

	assert(individual.active != NULL);

	return individual;
}

static void ee_individual_free(Individual* individual)
{
	assert(individual != NULL);

	ee_genome_free(&individual->genome);
	free(individual->active);

	individual->active = NULL;
}

static void ee_individual_copy(Individual* dst, const Individual* src, u32 node_count, u32 output_bits)
{
	ee_genome_copy(&dst->genome, &src->genome, node_count, output_bits);
	memcpy(dst->active, src->active, node_count * sizeof(u8));

	dst->fitness = src->fitness;
}

static Shape* ee_shapes_new(const Library* library)
{
	Shape* shapes = (Shape*)calloc(library->count, sizeof(Shape));

	assert(shapes != NULL);

	for (u32 f = 0; f < library->count; f++)
	{
		const Module* module = &library->modules[f];
		Shape*        shape  = &shapes[f];
		u32           offset = 0;

		shape->input_count  = module->input_count;
		shape->input_bits   = module->input_bits;
		shape->output_count = module->output_count;
		shape->output_bits  = module->output_bits;
		shape->cost         = module->cost;
		shape->truth        = module->truth;
		shape->fit          = module->fit;

		for (u32 k = 0; k < module->input_count; k++)
			shape->input_widths[k] = module->input_widths[k];

		for (u32 p = 0; p < module->output_count; p++)
		{
			shape->output_widths[p]   = module->output_widths[p];
			shape->output_offsets[p]  = (u8)offset;
			offset                   += module->output_widths[p];
		}
	}

	return shapes;
}

static Ref* ee_gene_ref(Genome* genome, u32 gene, u32 node_count)
{
	u32 node_genes = node_count * EE_GENES_PER_NODE;

	if (gene >= node_genes)
		return &genome->outputs[(gene - node_genes) / EE_GENES_PER_OUTPUT];

	assert(gene % EE_GENES_PER_NODE != 0);

	return &genome->nodes[gene / EE_GENES_PER_NODE].inputs[(gene % EE_GENES_PER_NODE - 1) / 3];
}

static void ee_journal_free(Journal* journal)
{
	free(journal->edits);
	free(journal->nodes);

	memset(journal, 0, sizeof(*journal));
}

static void ee_journal_note(Journal* journal, Genome* genome, u32 gene, u32 node_count)
{
	if (journal->count == journal->capacity)
	{
		journal->capacity = journal->capacity == 0 ? 256 : journal->capacity * 2;
		journal->edits    = (Edit*)realloc(journal->edits, journal->capacity * sizeof(Edit));

		assert(journal->edits != NULL);
	}

	Edit* edit = &journal->edits[journal->count++];

	edit->gene = gene;
	edit->save = ~0u;

	if (gene < node_count * EE_GENES_PER_NODE && gene % EE_GENES_PER_NODE == 0)
	{
		if (journal->saves == journal->save_capacity)
		{
			journal->save_capacity = journal->save_capacity == 0 ? 16 : journal->save_capacity * 2;
			journal->nodes         = (Node*)realloc(journal->nodes, (size_t)journal->save_capacity * 2 * sizeof(Node));

			assert(journal->nodes != NULL);
		}

		edit->save                     = journal->saves++;
		journal->nodes[2 * edit->save] = genome->nodes[gene / EE_GENES_PER_NODE];

		return;
	}

	edit->old = *ee_gene_ref(genome, gene, node_count);
}

static void ee_journal_undo(Journal* journal, Genome* genome, u32 node_count)
{
	for (u32 t = journal->count; t-- > 0;)
	{
		Edit* edit = &journal->edits[t];

		if (edit->save != ~0u)
		{
			Node* node = &genome->nodes[edit->gene / EE_GENES_PER_NODE];

			journal->nodes[2 * edit->save + 1] = *node;
			*node                              = journal->nodes[2 * edit->save];

			continue;
		}

		Ref* ref = ee_gene_ref(genome, edit->gene, node_count);

		edit->now = *ref;
		*ref      = edit->old;
	}
}

static void ee_journal_redo(const Journal* journal, Genome* genome, u32 node_count)
{
	for (u32 t = 0; t < journal->count; t++)
	{
		const Edit* edit = &journal->edits[t];

		if (edit->save != ~0u)
			genome->nodes[edit->gene / EE_GENES_PER_NODE] = journal->nodes[2 * edit->save + 1];
		else
			*ee_gene_ref(genome, edit->gene, node_count) = edit->now;
	}
}

static bool ee_gene_node(Ref ref, u32 input_count)
{
	return ref.id != EE_REF_ZERO && ref.id >= input_count;
}

static Ref ee_gate_resolve(const Task* task, Ref gene)
{
	if (gene.id == EE_REF_ZERO)
		return ee_ref_flip(ee_ref(EE_REF_ZERO, 0, 0), gene.inverted);

	if (gene.id < task->input_count)
		return ee_ref_flip(ee_ref(gene.id, 0, gene.offset % task->input_widths[gene.id]), gene.inverted);

	return ee_ref_flip(ee_ref(gene.id, 0, 0), gene.inverted);
}

static u32 ee_gate_cost(Ref a, Ref b, u32 cost)
{
	return EE_COST_AIG && ee_ref_equal(a, b) ? 0 : cost;
}

static u32 ee_mark_gates(const Genome* genome, u8* active, const Task* task, u32 node_count, u32 gate_cost, u32* cost)
{
	u32 n            = task->input_count;
	u32 active_count = 0;
	u32 total        = 0;

	memset(active, 0, node_count * sizeof(u8));

	for (u32 j = 0; j < task->output_bits; j++)
		if (ee_gene_node(genome->outputs[j], n))
			active[genome->outputs[j].id - n] = 1;

	for (u32 i = node_count; i-- > 0;)
	{
		if (!active[i])
			continue;

		Ref a = genome->nodes[i].inputs[0];
		Ref b = genome->nodes[i].inputs[1];

		active_count++;

		if (ee_gene_node(a, n))
			active[a.id - n] = 1;

		if (ee_gene_node(b, n))
			active[b.id - n] = 1;

		total += ee_gate_cost(ee_gate_resolve(task, a), ee_gate_resolve(task, b), gate_cost);
	}

	*cost = total;

	return active_count;
}

static u32 ee_gate_node_cost(const Task* task, const Node* node, u32 gate_cost)
{
	return ee_gate_cost(ee_gate_resolve(task, node->inputs[0]), ee_gate_resolve(task, node->inputs[1]), gate_cost);
}

static void ee_gate_users(const Genome* genome, const u8* active, const Task* task, u32 node_count, u16* users)
{
	u32 n = task->input_count;

	memset(users, 0, node_count * sizeof(u16));

	for (u32 j = 0; j < task->output_bits; j++)
		if (ee_gene_node(genome->outputs[j], n))
			users[genome->outputs[j].id - n]++;

	for (u32 i = 0; i < node_count; i++)
		for (u32 k = 0; active[i] && k < 2; k++)
			if (ee_gene_node(genome->nodes[i].inputs[k], n))
				users[genome->nodes[i].inputs[k].id - n]++;
}

static u32 ee_mark_active(const Genome* genome, u8* active, const Task* task, u32 node_count, const Shape* shapes)
{
	u32 n            = task->input_count;
	u32 active_count = 0;

	memset(active, 0, node_count * sizeof(u8));

	for (u32 j = 0; j < task->output_bits; j++)
		if (ee_gene_node(genome->outputs[j], n))
			active[genome->outputs[j].id - n] = 1;

	for (u32 i = node_count; i-- > 0;)
	{
		if (!active[i])
			continue;

		const Node* node  = &genome->nodes[i];
		u32         arity = shapes[node->function_index].input_count;

		active_count++;

		for (u32 k = 0; k < arity; k++)
			if (ee_gene_node(node->inputs[k], n))
				active[node->inputs[k].id - n] = 1;
	}

	return active_count;
}

static const u64* ee_genome_column(const Genome* genome, const Task* task, const Shape* shapes, const u64* values, Ref ref, u32 bit)
{
	if (ref.id == EE_REF_ZERO)
		return ee_zero_column;

	if (ref.id < task->input_count)
		return task->inputs + (size_t)(ee_module_port_offset(task->input_widths, ref.id) + ref.offset + bit) * task->words;

	const Shape* shape = &shapes[genome->nodes[ref.id - task->input_count].function_index];
	u32          slot  = (ref.id - task->input_count) * EE_NODE_SLOT_BITS + shape->output_offsets[ref.port] + ref.offset + bit;

	return values + (size_t)slot * task->words;
}

static Ref ee_shape_resolve(const Shape* shapes, const Genome* genome, u32 input_count, const u8* input_widths, Ref gene, u32 width)
{
	u32       ports  = 1;
	const u8* widths = NULL;

	if (gene.id == EE_REF_ZERO)
		return ee_ref_flip(ee_ref(EE_REF_ZERO, 0, 0), width == 1 ? gene.inverted : 0);

	if (EE_PORT_BUCKETS && gene.id >= input_count)
	{
		const Shape* shape = &shapes[genome->nodes[gene.id - input_count].function_index];

		return ee_port_fit_pick(&shape->fit, shape->output_widths, gene, width);
	}

	if (gene.id < input_count)
		widths = &input_widths[gene.id];
	else
	{
		const Shape* shape = &shapes[genome->nodes[gene.id - input_count].function_index];

		ports  = shape->output_count;
		widths = shape->output_widths;
	}

	for (u32 i = 0; i < ports; i++)
	{
		u32 port = (gene.port + i) % ports;

		if (widths[port] >= width)
			return ee_ref_flip(ee_ref(gene.id, port, gene.offset % (widths[port] - width + 1)), width == 1 ? gene.inverted : 0);
	}

	return ee_ref(EE_REF_ZERO, 0, 0);
}

static void ee_eval_shape(const Library* library, const Shape* shapes, u32 function, const u64* const* in, u64** out, u32 words)
{
	const Shape* shape = &shapes[function];

	if (function != EE_GATE && shape->input_bits <= EE_LUT_MAX_ARITY)
	{
		for (u32 j = 0; j < shape->output_bits; j++)
			ee_kernel_lut(out[j], shape->truth[j], shape->input_bits, in, words);

		return;
	}

	ee_eval_module(library, function, in, out, words);
}

static const u64* ee_gate_column(const Task* task, const u64* values, Ref ref)
{
	u32 words = task->words;

	if (ref.id == EE_REF_ZERO)
		return ee_zero_column;

	if (ref.id < task->input_count)
		return task->inputs + (size_t)(ee_module_port_offset(task->input_widths, ref.id) + ref.offset) * words;

	return values + (size_t)(ref.id - task->input_count) * words;
}

static Fitness ee_evaluate_gates(const Genome* genome, const u8* active, u32 active_count, u64* values, const Task* task, u32 node_count, u32 gate_cost, u32* errors)
{
	Fitness fitness = { 0 };
	u32     words   = task->words;
	u64     invert  = EE_COST_AIG ? 0 : ~0ull;

	fitness.active_count = active_count;

	for (u32 i = 0; i < node_count; i++)
	{
		if (!active[i])
			continue;

		const Node* node = &genome->nodes[i];
		Ref         a    = ee_gate_resolve(task, node->inputs[0]);
		Ref         b    = ee_gate_resolve(task, node->inputs[1]);

		ee_kernel_gate(values + (size_t)i * words, ee_gate_column(task, values, a), ee_gate_column(task, values, b), a.inverted ? ~0ull : 0, b.inverted ? ~0ull : 0, invert, NULL, words);

		fitness.cost += ee_gate_cost(a, b, gate_cost);
	}

	for (u32 j = 0; j < task->output_bits; j++)
	{
		Ref ref   = ee_gate_resolve(task, genome->outputs[j]);
		u32 wrong = ee_kernel_errors(ee_gate_column(task, values, ref), task->targets + (size_t)j * words, ref.inverted ? ~0ull : 0, task->last_mask, words);

		if (errors != NULL)
			errors[j] = wrong;

		fitness.correct += task->rows - wrong;
	}

	return fitness;
}

static Fitness ee_evaluate(const Genome* genome, u8* active, u64* values, const Task* task, u32 node_count, const Library* library, const Shape* shapes)
{
	Fitness fitness = { 0 };
	u32     n       = task->input_count;
	u32     words   = task->words;

	fitness.active_count = ee_mark_active(genome, active, task, node_count, shapes);

	bool gates = EE_FAST_GATES;

	for (u32 i = 0; i < node_count && gates; i++)
		gates = !active[i] || genome->nodes[i].function_index == EE_GATE;

	if (gates)
		return ee_evaluate_gates(genome, active, fitness.active_count, values, task, node_count, shapes[EE_GATE].cost, NULL);

	u64* flipped = values + (size_t)node_count * EE_NODE_SLOT_BITS * words;

	for (u32 i = 0; i < node_count; i++)
	{
		if (!active[i])
			continue;

		const Node*  node  = &genome->nodes[i];
		const Shape* shape = &shapes[node->function_index];
		const u64*   in[EE_MAX_MODULE_BITS];
		u64*         out[EE_MAX_MODULE_BITS];
		u32          count = 0;
		Ref          pair[2];

		for (u32 k = 0; k < shape->input_count; k++)
		{
			Ref ref = ee_shape_resolve(shapes, genome, n, task->input_widths, node->inputs[k], shape->input_widths[k]);

			if (k < 2)
				pair[k] = ref;

			for (u32 b = 0; b < shape->input_widths[k]; b++, count++)
			{
				in[count] = ee_genome_column(genome, task, shapes, values, ref, b);

				if (ref.inverted)
				{
					ee_kernel_not(flipped + (size_t)count * words, in[count], words);
					in[count] = flipped + (size_t)count * words;
				}
			}
		}

		for (u32 j = 0; j < shape->output_bits; j++)
			out[j] = values + (size_t)(i * EE_NODE_SLOT_BITS + j) * words;

		ee_eval_shape(library, shapes, node->function_index, in, out, words);

		fitness.cost += node->function_index == EE_GATE ? ee_gate_cost(pair[0], pair[1], shape->cost) : shape->cost;
	}

	for (u32 j = 0; j < task->output_bits; j++)
	{
		Ref ref = ee_shape_resolve(shapes, genome, n, task->input_widths, genome->outputs[j], 1);

		fitness.correct += task->rows - ee_kernel_errors(ee_genome_column(genome, task, shapes, values, ref, 0), task->targets + (size_t)j * words, ref.inverted ? ~0ull : 0, task->last_mask, words);
	}

	return fitness;
}

static bool ee_fitness_better(Fitness a, Fitness b)
{
	if (a.correct != b.correct)
		return a.correct > b.correct;

	if (a.cost != b.cost)
		return a.cost < b.cost;

	return a.active_count < b.active_count;
}

static bool ee_fitness_accept(Fitness child, Fitness parent, u32 max_correct, u32 cap)
{
	if (child.correct != parent.correct)
		return child.correct > parent.correct;

	if (EE_FREE_COST && parent.correct < max_correct)
		return cap == 0 || child.cost <= parent.cost || child.cost <= cap;

	return !ee_fitness_better(parent, child);
}

static u64 ee_fitness_penalty(Fitness fitness, u32 max_correct)
{
	return (u64)EE_DEBT_OMEGA * (max_correct - fitness.correct) + fitness.cost;
}

static void ee_source_ports(const Genome* genome, const Task* task, const Shape* shapes, u32 id, u32* ports, u8* widths)
{
	if (id == EE_REF_ZERO || id < task->input_count)
	{
		*ports    = 1;
		widths[0] = id == EE_REF_ZERO ? 1 : task->input_widths[id];

		return;
	}

	const Shape* shape = &shapes[genome->nodes[id - task->input_count].function_index];

	*ports = shape->output_count;

	for (u32 p = 0; p < shape->output_count; p++)
		widths[p] = shape->output_widths[p];
}

static bool ee_mutate_ref(Ref* ref, u32 part, u32 address_limit, u32 width, const Genome* genome, const Task* task, const Shape* shapes, u64* rng)
{
	if (part == 0)
	{
		if (address_limit < 2)
			return false;

		ref->id = (u16)(ref->id < address_limit ? ee_rand_other(rng, address_limit, ref->id) : ee_rand_below(rng, address_limit));

		return true;
	}

	u32 ports;
	u8  widths[EE_MAX_PORTS];

	ee_source_ports(genome, task, shapes, ref->id, &ports, widths);

	bool bucket = EE_PORT_MUTATION_FIX && EE_PORT_BUCKETS && ref->id != EE_REF_ZERO && ref->id >= task->input_count;

	if (part == 1)
	{
		if (bucket)
		{
			u32 count = shapes[genome->nodes[ref->id - task->input_count].function_index].fit.count[width];

			if (count < 2)
				return false;

			ref->port = (u8)ee_rand_other(rng, count, ref->port % count);

			return true;
		}

		if (ports < 2)
			return false;

		ref->port = (u8)ee_rand_other(rng, ports, ref->port % ports);

		return true;
	}

	Ref resolved = ee_shape_resolve(shapes, genome, task->input_count, task->input_widths, *ref, width);

	if (resolved.id == EE_REF_ZERO)
		return false;

	u32  range = widths[resolved.port] - width + 1;
	bool flip  = EE_COST_AIG && width == 1;

	if (range < 2 && !flip)
		return false;

	if (!bucket)
		ref->port = resolved.port;

	if (flip && (range < 2 || (ee_rand_u64(rng) & 1)))
	{
		ref->offset    = resolved.offset;
		ref->inverted ^= 1;

		return true;
	}

	ref->offset = (u8)ee_rand_other(rng, range, resolved.offset);

	return true;
}

#define EE_INHERIT_SPAN     (8)

typedef struct ModuleStats
{
	u32 tries[EE_MAX_MODULES];
	u32 wins[EE_MAX_MODULES];
	u8  hidden[EE_MAX_MODULES];
	f64 weights[EE_MAX_MODULES];
} ModuleStats;

static f64 ee_rand_unit(u64* rng)
{
	return (f64)(ee_rand_u64(rng) >> 11) * (1.0 / 9007199254740992.0);
}

static void ee_stats_weigh(ModuleStats* stats, u32 first, u32 allowed)
{
	for (u32 f = first; f < allowed; f++)
		stats->weights[f] = stats->hidden[f] ? 0.0 : (stats->wins[f] + 1.0) / (stats->tries[f] + 2.0);
}

static u32 ee_pick_module(const ModuleStats* stats, u32 first, u32 allowed, u32 current, u64* rng)
{
	f64 total = 0.0;

	for (u32 f = first; f < allowed; f++)
		total += f == current ? 0.0 : stats->weights[f];

	f64 target = ee_rand_unit(rng) * total;

	for (u32 f = first; f < allowed; f++)
	{
		if (f == current)
			continue;

		target -= stats->weights[f];

		if (target < 0.0)
			return f;
	}

	return current == first ? first + 1 : first;
}

static Ref ee_virgin_ref(void)
{
	return ee_ref(EE_REF_ZERO, EE_VIRGIN_PORT, 0);
}

static bool ee_virgin(Ref ref)
{
	return ref.id == EE_REF_ZERO && ref.port == EE_VIRGIN_PORT;
}

static void ee_inherit_inputs(Node* node, u32 old_arity, u32 new_arity, u32 address_limit, u64* rng)
{
	for (u32 k = old_arity; k < new_arity; k++)
	{
		if (EE_STICKY_INPUTS && !ee_virgin(node->inputs[k]))
			continue;

		if (old_arity > 0 && (ee_rand_u64(rng) & 1))
		{
			node->inputs[k] = node->inputs[ee_rand_below(rng, old_arity)];
			continue;
		}

		u32 low = address_limit > EE_INHERIT_SPAN ? address_limit - EE_INHERIT_SPAN : 0;

		node->inputs[k] = ee_ref(low + ee_rand_below(rng, address_limit - low), ee_rand_below(rng, EE_MAX_PORTS), ee_rand_below(rng, EE_MAX_WIDTH));
	}
}

static bool ee_mutate_gene(Genome* genome, const u8* active, u32 gene, const Task* task, u32 node_count, const Shape* shapes, u32 first, u32 allowed, const ModuleStats* stats, s32* chosen, bool* changed, u64* rng)
{
	u32 n          = task->input_count;
	u32 node_genes = node_count * EE_GENES_PER_NODE;

	if (gene >= node_genes)
	{
		u32 j    = (gene - node_genes) / EE_GENES_PER_OUTPUT;
		u32 part = (gene - node_genes) % EE_GENES_PER_OUTPUT;

		*changed = ee_mutate_ref(&genome->outputs[j], part, n + node_count, 1, genome, task, shapes, rng);

		return *changed;
	}

	u32   index  = gene / EE_GENES_PER_NODE;
	u32   slot   = gene % EE_GENES_PER_NODE;
	Node* node   = &genome->nodes[index];
	u32   arity  = shapes[node->function_index].input_count;

	if (slot == 0)
	{
		*changed = allowed >= first + 2;

		if (!*changed)
			return false;

		node->function_index = (u8)ee_pick_module(stats, first, allowed, node->function_index, rng);

		ee_inherit_inputs(node, arity, shapes[node->function_index].input_count, n + index, rng);

		if (active[index])
			*chosen = node->function_index;

		return active[index];
	}

	u32 k     = (slot - 1) / 3;
	u32 part  = (slot - 1) % 3;
	u32 width = k < arity ? shapes[node->function_index].input_widths[k] : 1;

	*changed = ee_mutate_ref(&node->inputs[k], part, n + index, width, genome, task, shapes, rng);

	return *changed && active[index] && k < arity;
}

static bool ee_mutate_gate_ref(Ref* ref, u32 part, u32 address_limit, const Task* task, u64* rng)
{
	if (part == 0)
	{
		if (address_limit < 2)
			return false;

		ref->id = (u16)(ref->id < address_limit ? ee_rand_other(rng, address_limit, ref->id) : ee_rand_below(rng, address_limit));

		return true;
	}

	if (part == 1 || ref->id == EE_REF_ZERO)
		return false;

	u32  range  = ref->id < task->input_count ? task->input_widths[ref->id] : 1;
	u32  offset = ref->offset % range;
	bool flip   = EE_COST_AIG;

	if (range < 2 && !flip)
		return false;

	ref->port = 0;

	if (flip && (range < 2 || (ee_rand_u64(rng) & 1)))
	{
		ref->offset    = (u8)offset;
		ref->inverted ^= 1;

		return true;
	}

	ref->offset = (u8)ee_rand_other(rng, range, offset);

	return true;
}

static bool ee_mutate_gate(Genome* genome, const u8* active, u32 gene, const Task* task, u32 node_count, bool* changed, u64* rng)
{
	u32 n          = task->input_count;
	u32 node_genes = node_count * EE_GENES_PER_NODE;

	if (gene >= node_genes)
	{
		*changed = ee_mutate_gate_ref(&genome->outputs[(gene - node_genes) / EE_GENES_PER_OUTPUT], (gene - node_genes) % EE_GENES_PER_OUTPUT, n + node_count, task, rng);

		return *changed;
	}

	u32 index = gene / EE_GENES_PER_NODE;
	u32 slot  = gene % EE_GENES_PER_NODE;

	*changed = false;

	if (slot == 0)
		return false;

	u32 k = (slot - 1) / 3;

	*changed = ee_mutate_gate_ref(&genome->nodes[index].inputs[k], (slot - 1) % 3, n + index, task, rng);

	return *changed && active[index] && k < 2;
}

static bool ee_gate_gene_mutable(u32 gene, u32 node_count)
{
	u32 node_genes = node_count * EE_GENES_PER_NODE;

	if (gene >= node_genes)
		return (gene - node_genes) % EE_GENES_PER_OUTPUT != 1;

	u32 slot = gene % EE_GENES_PER_NODE;

	return slot != 0 && (slot - 1) % 3 != 1;
}

static u32 ee_rand_scaled(u64* rng, u32 bound)
{
	assert(bound > 0);

	return (u32)(((ee_rand_u64(rng) >> 32) * bound) >> 32);
}

static u32 ee_mutation_span(const Shape* shapes, u32 allowed, bool gates)
{
	u32 span = 0;

	if (gates)
		return 2;

	for (u32 f = 0; f < allowed; f++)
		span = shapes[f].input_count > span ? shapes[f].input_count : span;

	return span;
}

static u32 ee_live_count(u32 node_count, u32 output_bits, u32 span, bool gates)
{
	return gates ? node_count * 4 + output_bits * 2 : node_count * (1 + 3 * span) + output_bits * EE_GENES_PER_OUTPUT;
}

static u32 ee_live_gene(const Genome* genome, const Shape* shapes, u32 draw, u32 node_count, u32 span, bool gates)
{
	u32 node_genes = node_count * EE_GENES_PER_NODE;

	if (gates)
	{
		if (draw >= node_count * 4)
			return node_genes + (draw - node_count * 4) / 2 * EE_GENES_PER_OUTPUT + (draw % 2) * 2;

		return draw / 4 * EE_GENES_PER_NODE + 1 + (draw / 2 % 2) * 3 + (draw % 2) * 2;
	}

	u32 per = 1 + 3 * span;

	if (draw >= node_count * per)
		return node_genes + draw - node_count * per;

	u32 index = draw / per;
	u32 slot  = draw % per;

	if (slot != 0 && (slot - 1) / 3 >= shapes[genome->nodes[index].function_index].input_count)
		return ~0u;

	return index * EE_GENES_PER_NODE + slot;
}

static s32 ee_mutate_active(Genome* genome, const u8* active, const Task* task, u32 node_count, const Shape* shapes, u32 first, u32 allowed, const ModuleStats* stats, bool gates, Journal* journal, u64* rng)
{
	u32 span       = ee_mutation_span(shapes, allowed, gates);
	u32 gene_count = EE_FAST_MUTATION ? ee_live_count(node_count, task->output_bits, span, gates) : node_count * EE_GENES_PER_NODE + task->output_bits * EE_GENES_PER_OUTPUT;

	assert(!gates || (first == EE_GATE && allowed == EE_GATE + 1));

	for (u32 attempt = 0; attempt < 100000; attempt++)
	{
		u32  gene    = EE_FAST_MUTATION ? ee_rand_scaled(rng, gene_count) : ee_rand_below(rng, gene_count);
		s32  chosen  = -1;
		bool changed = false;

		if (EE_FAST_MUTATION)
			gene = ee_live_gene(genome, shapes, gene, node_count, span, gates);

		if (gene == ~0u)
			continue;

		if (journal != NULL && (!gates || ee_gate_gene_mutable(gene, node_count)))
			ee_journal_note(journal, genome, gene, node_count);

		if (gates)
		{
			if (ee_mutate_gate(genome, active, gene, task, node_count, &changed, rng))
				return -1;

			continue;
		}

		if (ee_mutate_gene(genome, active, gene, task, node_count, shapes, first, allowed, stats, &chosen, &changed, rng))
			return chosen;
	}

	return -1;
}

static Ref ee_island_ref(Ref ref, u32 width, u64* rng)
{
	ref.inverted = EE_COST_AIG && width == 1 ? (u8)(ee_rand_u64(rng) & 1) : 0;

	return ref;
}

static u32 ee_hide_modules(ModuleStats* stats, const Library* library, u32 first, u32 allowed, f64 rate, u64* rng)
{
	u32 hidden = 0;

	for (u32 f = first; f < allowed; f++)
	{
		const Module* module = &library->modules[f];

		stats->hidden[f]  = (u8)(f != EE_GATE && module->cost > 1 && ee_rand_unit(rng) < rate);
		hidden           += stats->hidden[f];
	}

	return hidden;
}

static u32 ee_kick_module(const ModuleStats* stats, u32 first, u32 allowed, u64* rng)
{
	u32 visible = 0;

	for (u32 f = first; f < allowed; f++)
		visible += !stats->hidden[f];

	if (visible == 0)
		return first + ee_rand_below(rng, allowed - first);

	u32 pick = ee_rand_below(rng, visible);

	for (u32 f = first; f < allowed; f++)
		if (!stats->hidden[f] && pick-- == 0)
			return f;

	return first;
}

static void ee_regrow(Genome* genome, const u8* island, const Task* task, u32 node_count, const Library* library, u32 first, u32 allowed, const ModuleStats* stats, u64* rng)
{
	u32  n      = task->input_count;
	Ref* leaves = (Ref*)calloc((size_t)node_count * EE_NODE_ARITY, sizeof(Ref));

	assert(leaves != NULL);

	u32 leaf_count = 0;

	for (u32 i = 0; i < node_count; i++)
	{
		u32 arity = library->modules[genome->nodes[i].function_index].input_count;

		for (u32 k = 0; island[i] && k < arity; k++)
		{
			Ref ref = genome->nodes[i].inputs[k];

			if (!ee_gene_node(ref, n) || !island[ref.id - n])
				leaves[leaf_count++] = ref;
		}
	}

	u32 before = 0;

	for (u32 i = 0; i < node_count; i++)
	{
		if (!island[i])
			continue;

		Node* node = &genome->nodes[i];

		node->function_index = (u8)ee_kick_module(stats, first, allowed, rng);

		const Module* module = &library->modules[node->function_index];
		u32           usable = 0;

		for (u32 l = 0; l < leaf_count; l++)
			usable += leaves[l].id < n + i;

		for (u32 k = 0; k < module->input_count; k++)
		{
			u32 width = module->input_widths[k];
			u32 pick  = ee_rand_below(rng, usable + before > 0 ? usable + before : 1);

			if (usable + before == 0)
			{
				node->inputs[k] = ee_island_ref(ee_random_ref(n + i, rng), width, rng);
				continue;
			}

			if (pick < before)
			{
				u32 seen = 0;

				for (u32 j = 0; j < i; j++)
				{
					if (island[j] && seen++ == pick)
					{
						node->inputs[k] = ee_island_ref(ee_ref(n + j, ee_rand_below(rng, EE_MAX_PORTS), ee_rand_below(rng, EE_MAX_WIDTH)), width, rng);
						break;
					}
				}

				continue;
			}

			pick -= before;

			for (u32 l = 0; l < leaf_count; l++)
			{
				if (leaves[l].id < n + i && pick-- == 0)
				{
					node->inputs[k] = ee_island_ref(leaves[l], width, rng);
					break;
				}
			}
		}

		before++;
	}

	free(leaves);
}

static u32 ee_island_kick(Genome* genome, const u8* active, const Task* task, u32 node_count, const Library* library, u32 first, u32 allowed, const ModuleStats* stats, f64 fraction, u64* rng)
{
	u32  n       = task->input_count;
	u32* list    = (u32*)calloc(node_count, sizeof(u32));
	u32* start   = (u32*)calloc(node_count + 1, sizeof(u32));
	u32* users   = (u32*)calloc((size_t)node_count * EE_NODE_ARITY, sizeof(u32));
	u32* queue   = (u32*)calloc(node_count, sizeof(u32));
	u8*  island  = (u8*)calloc(node_count, sizeof(u8));
	u32  count   = 0;

	assert(list != NULL && start != NULL && users != NULL && queue != NULL && island != NULL);

	for (u32 i = 0; i < node_count; i++)
	{
		if (active[i])
			list[count++] = i;

		u32 arity = library->modules[genome->nodes[i].function_index].input_count;

		for (u32 k = 0; active[i] && k < arity; k++)
			if (ee_gene_node(genome->nodes[i].inputs[k], n))
				start[genome->nodes[i].inputs[k].id - n + 1]++;
	}

	for (u32 i = 0; i < node_count; i++)
		start[i + 1] += start[i];

	u32* fill = (u32*)calloc(node_count, sizeof(u32));

	assert(fill != NULL);

	for (u32 c = 0; c < count; c++)
	{
		u32 i     = list[c];
		u32 arity = library->modules[genome->nodes[i].function_index].input_count;

		for (u32 k = 0; k < arity; k++)
		{
			u32 id = genome->nodes[i].inputs[k].id;

			if (id != EE_REF_ZERO && id >= n)
				users[start[id - n] + fill[id - n]++] = i;
		}
	}

	u32 target  = count == 0 ? 0 : (u32)(fraction * count + 0.5);
	u32 islands = 1 + ee_rand_below(rng, EE_KICK_ISLANDS);
	u32 marked  = 0;
	u32 head    = 0;

	target = target < 1 ? 1 : target;
	target = target > count ? count : target;

	for (u32 s = 0; s < islands && marked < target; s++)
	{
		u32 center = list[ee_rand_below(rng, count)];

		if (island[center])
			continue;

		island[center]   = 1;
		queue[marked++]  = center;
	}

	while (head < marked && marked < target)
	{
		u32 i     = queue[head++];
		u32 arity = library->modules[genome->nodes[i].function_index].input_count;

		for (u32 k = 0; k < arity && marked < target; k++)
		{
			u32 id = genome->nodes[i].inputs[k].id;

			if (id != EE_REF_ZERO && id >= n && active[id - n] && !island[id - n])
			{
				island[id - n]   = 1;
				queue[marked++]  = id - n;
			}
		}

		for (u32 u = start[i]; u < start[i + 1] && marked < target; u++)
		{
			if (!island[users[u]])
			{
				island[users[u]] = 1;
				queue[marked++]  = users[u];
			}
		}
	}

	ee_regrow(genome, island, task, node_count, library, first, allowed, stats, rng);

	free(list);
	free(start);
	free(users);
	free(queue);
	free(island);
	free(fill);

	return marked;
}

static u32 ee_cone_kick(Genome* genome, const u8* active, const Task* task, u32 node_count, const Library* library, u32 first, u32 allowed, const ModuleStats* stats, f64 fraction, u8* cone, u64* rng)
{
	u32  n     = task->input_count;
	u32  words = (node_count + 63) / 64;
	u64* bits  = (u64*)calloc((size_t)node_count * words, sizeof(u64));
	u32* sizes = (u32*)calloc(node_count, sizeof(u32));
	u32* picks = (u32*)calloc(node_count, sizeof(u32));
	u32  count = 0;

	assert(bits != NULL && sizes != NULL && picks != NULL && cone != NULL);

	memset(cone, 0, node_count * sizeof(u8));

	for (u32 i = 0; i < node_count; i++)
	{
		if (!active[i])
			continue;

		u64* own   = &bits[(size_t)i * words];
		u32  arity = library->modules[genome->nodes[i].function_index].input_count;

		own[i / 64] |= 1ull << (i % 64);

		for (u32 k = 0; k < arity; k++)
		{
			Ref ref = genome->nodes[i].inputs[k];

			if (!ee_gene_node(ref, n))
				continue;

			assert(ref.id - n < i && active[ref.id - n]);

			const u64* from = &bits[(size_t)(ref.id - n) * words];

			for (u32 w = 0; w < words; w++)
				own[w] |= from[w];
		}

		for (u32 w = 0; w < words; w++)
			sizes[i] += ee_popcount_u64(own[w]);

		count++;
	}

	u32 size = 0;

	if (count > 0)
	{
		u32 target = (u32)(fraction * count + 0.5);
		u32 best   = UINT32_MAX;
		u32 found  = 0;

		target = target < 1 ? 1 : target;
		target = target > count ? count : target;

		for (u32 i = 0; i < node_count; i++)
		{
			u32 gap = sizes[i] > target ? sizes[i] - target : target - sizes[i];

			if (active[i] && gap < best)
				best = gap;
		}

		for (u32 i = 0; i < node_count; i++)
		{
			u32 gap = sizes[i] > target ? sizes[i] - target : target - sizes[i];

			if (active[i] && gap <= best + (target + 3) / 4)
				picks[found++] = i;
		}

		assert(found > 0);

		u32 root = picks[ee_rand_below(rng, found)];

		for (u32 i = 0; i <= root; i++)
			cone[i] = (u8)((bits[(size_t)root * words + i / 64] >> (i % 64)) & 1);

		size = sizes[root];

		ee_regrow(genome, cone, task, node_count, library, first, allowed, stats, rng);
	}

	free(bits);
	free(sizes);
	free(picks);

	return size;
}

static u32 ee_output_cone_kick(Genome* genome, const u8* active, const Task* task, u32 node_count, const Library* library, u32 first, u32 allowed, const ModuleStats* stats, const u32* errors, u32 target, u8* cone, u64* rng)
{
	u32 n        = task->input_count;
	u32 eligible = 0;
	u32 pick     = 0;

	assert(cone != NULL && target > 0);

	memset(cone, 0, node_count * sizeof(u8));

	for (u32 j = 0; j < task->output_bits; j++)
		eligible += ee_gene_node(genome->outputs[j], n) && (errors == NULL || errors[j] > 0);

	if (eligible == 0)
		return 0;

	pick = ee_rand_below(rng, eligible);

	u32 output = 0;

	for (u32 j = 0; j < task->output_bits; j++)
	{
		if (!ee_gene_node(genome->outputs[j], n) || (errors != NULL && errors[j] == 0))
			continue;

		if (pick-- == 0)
		{
			output = j;
			break;
		}
	}

	u32  words  = (node_count + 63) / 64;
	u8*  reach  = (u8*)calloc(node_count, sizeof(u8));
	u8*  region = (u8*)calloc(node_count, sizeof(u8));
	u64* bits   = (u64*)calloc((size_t)node_count * words, sizeof(u64));
	u32* sizes  = (u32*)calloc(node_count, sizeof(u32));
	u32* picks  = (u32*)calloc(node_count, sizeof(u32));

	assert(reach != NULL && region != NULL && bits != NULL && sizes != NULL && picks != NULL);

	for (u32 j = 0; j < task->output_bits; j++)
		if (ee_gene_node(genome->outputs[j], n))
			reach[genome->outputs[j].id - n] |= (u8)(j == output ? 1 : 2);

	for (u32 i = node_count; i-- > 0;)
	{
		if (!active[i] || reach[i] == 0)
			continue;

		u32 arity = library->modules[genome->nodes[i].function_index].input_count;

		for (u32 k = 0; k < arity; k++)
			if (ee_gene_node(genome->nodes[i].inputs[k], n))
				reach[genome->nodes[i].inputs[k].id - n] |= reach[i];
	}

	u32 exclusive = 0;

	for (u32 i = 0; i < node_count; i++)
		exclusive += active[i] && reach[i] == 1;

	bool own   = exclusive >= target;
	u32  count = 0;

	for (u32 i = 0; i < node_count; i++)
	{
		region[i] = (u8)(active[i] && (own ? reach[i] == 1 : (reach[i] & 1) != 0));

		if (!region[i])
			continue;

		u64* set   = &bits[(size_t)i * words];
		u32  arity = library->modules[genome->nodes[i].function_index].input_count;

		set[i / 64] |= 1ull << (i % 64);

		for (u32 k = 0; k < arity; k++)
		{
			Ref ref = genome->nodes[i].inputs[k];

			if (!ee_gene_node(ref, n) || !region[ref.id - n])
				continue;

			assert(ref.id - n < i);

			const u64* from = &bits[(size_t)(ref.id - n) * words];

			for (u32 w = 0; w < words; w++)
				set[w] |= from[w];
		}

		for (u32 w = 0; w < words; w++)
			sizes[i] += ee_popcount_u64(set[w]);

		count++;
	}

	u32 size = 0;

	if (count > 0)
	{
		u32 goal  = target < count ? target : count;
		u32 best  = UINT32_MAX;
		u32 found = 0;

		for (u32 i = 0; i < node_count; i++)
		{
			u32 gap = sizes[i] > goal ? sizes[i] - goal : goal - sizes[i];

			if (region[i] && gap < best)
				best = gap;
		}

		for (u32 i = 0; i < node_count; i++)
		{
			u32 gap = sizes[i] > goal ? sizes[i] - goal : goal - sizes[i];

			if (region[i] && gap <= best + (goal + 3) / 4)
				picks[found++] = i;
		}

		assert(found > 0);

		u32 root = picks[ee_rand_below(rng, found)];

		for (u32 i = 0; i <= root; i++)
			cone[i] = (u8)((bits[(size_t)root * words + i / 64] >> (i % 64)) & 1);

		size = sizes[root];

		ee_regrow(genome, cone, task, node_count, library, first, allowed, stats, rng);
	}

	free(reach);
	free(region);
	free(bits);
	free(sizes);
	free(picks);

	return size;
}

static void ee_report(u64 generation, Fitness fitness, u32 max_correct)
{
	printf("generation %10llu   correct %6u / %-6u   cost %4u   active %4u%s\n", (unsigned long long)generation, fitness.correct, max_correct, fitness.cost, fitness.active_count, fitness.correct == max_correct ? "   solved" : "");
}

typedef void (*EvolveHook)(void* user, u64 generation, const Individual* parent, u32 node_count, bool improved);

typedef struct Evolver
{
	const Task*    task;
	const Library* library;
	u32            first;
	u32            allowed;
	u32            node_count;
	u32            max_correct;
	bool           verbose;
	bool           started;
	bool           explore;
	u64            rng;
	u64            generation;
	u64            solved_at;
	Individual     parent;
	Individual     best;
	Individual     children[EE_LAMBDA];
	u64*           values;
	ModuleStats    stats;
	f64            gap;
	u64            best_at;
	u64            quiet_since;
	u32            fails;
	u32            kicks;
	u32            rescues;
	bool           debt;
	u64            debt_since;
	u32            debts;
	u32            repaid;
	u32            returned;
	u64            debt_depth;
	Shape*         shapes;
	Journal        journal[EE_LAMBDA];
	bool           gates;
	bool           cached;
	u64*           columns;
	u64*           scratch[EE_LAMBDA];
	u8*            fresh[EE_LAMBDA];
	u32*           fresh_list[EE_LAMBDA];
	u32            fresh_count[EE_LAMBDA];
	u32            errors[EE_NET_MAX_OUTPUT_BITS];
	u32            child_errors[EE_LAMBDA][EE_NET_MAX_OUTPUT_BITS];
	u8             outputs_changed[EE_NET_MAX_OUTPUT_BITS];
	u16*           users;
	u16*           child_users[EE_LAMBDA];
	u32*           stack;
	u32*           drop;
	u32*           places;
	Ref*           place_old;
	u32            place_count;
	u64*           want;
	u64*           care;
	u8*            cone;
	u32            directs;
	u32            direct_gains;
	u32            direct_accepted;
	u32            cost_cap;
	bool           debt_used;
	u32            debt_spent;
	u32            rotated;
	bool           kick_solved;
	u64            fan_since;
	u32            fan_mark;
	u32            fan_copies;
	u32            fan_gains;
	u16*           shrink_refs;
	u32*           shrink_freed;
	u32*           shrink_kept;
	u32*           shrink_genes;
	Ref*           shrink_edits;
	u32            shrink_count;
	u32            shrink_places;
	u32            shrink_counts[EE_LAMBDA];
	u32            shrink_mark;
	u32            shrink_stamp;
	Ref            shrink_lits[EE_SHRINK_LITERALS];
	u32            resubs;
	u32            resub_accepted;
	u32            resub_gains;
} Evolver;

typedef struct ShrinkBest
{
	s32  gain;
	Ref  a;
	Ref  b;
	bool pair;
	u32  count;
} ShrinkBest;

static void ee_genome_virgin(Genome* genome, u32 node_count, const Library* library)
{
	for (u32 i = 0; i < node_count; i++)
	{
		Node* node = &genome->nodes[i];

		for (u32 k = library->modules[node->function_index].input_count; k < EE_NODE_ARITY; k++)
			node->inputs[k] = ee_virgin_ref();
	}
}

static void ee_evolver_buffers(Evolver* evolver)
{
	size_t column = (size_t)evolver->node_count * evolver->task->words;

	free(evolver->values);
	free(evolver->columns);
	free(evolver->want);

	evolver->values  = NULL;
	evolver->columns = NULL;
	evolver->want    = NULL;
	evolver->care    = NULL;
	evolver->cached  = false;

	for (u32 c = 0; c < EE_LAMBDA; c++)
	{
		free(evolver->scratch[c]);

		evolver->scratch[c] = NULL;
	}

	if (!evolver->gates)
	{
		evolver->values = (u64*)calloc(((size_t)evolver->node_count * EE_NODE_SLOT_BITS + EE_MAX_MODULE_BITS) * evolver->task->words, sizeof(u64));

		assert(evolver->values != NULL);

		return;
	}

	evolver->columns = (u64*)calloc(column, sizeof(u64));
	evolver->want    = (u64*)calloc((size_t)evolver->task->words * 2, sizeof(u64));
	evolver->care    = evolver->want + evolver->task->words;

	assert(evolver->columns != NULL && evolver->want != NULL);

	for (u32 c = 0; c < EE_LAMBDA; c++)
	{
		evolver->scratch[c] = (u64*)calloc(column, sizeof(u64));

		assert(evolver->scratch[c] != NULL);
	}
}

static Fitness ee_evolver_evaluate(Evolver* evolver, Individual* individual)
{
	const Task* task       = evolver->task;
	u32         node_count = evolver->node_count;

	if (!evolver->gates)
		return ee_evaluate(&individual->genome, individual->active, evolver->values, task, node_count, evolver->library, evolver->shapes);

	u32     cost         = 0;
	u32     gate_cost    = evolver->shapes[EE_GATE].cost;
	u32     active_count = ee_mark_gates(&individual->genome, individual->active, task, node_count, gate_cost, &cost);
	Fitness fitness      = ee_evaluate_gates(&individual->genome, individual->active, active_count, evolver->columns, task, node_count, gate_cost, evolver->errors);

	assert(fitness.cost == cost);

	evolver->cached = individual == &evolver->parent;

	if (evolver->cached)
		ee_gate_users(&individual->genome, individual->active, task, node_count, evolver->users);

	return fitness;
}

static u32 ee_gene_place(u32 gene, u32 node_count)
{
	u32 node_genes = node_count * EE_GENES_PER_NODE;

	if (gene >= node_genes)
		return node_count * 2 + (gene - node_genes) / EE_GENES_PER_OUTPUT;

	u32 slot = gene % EE_GENES_PER_NODE;

	if (slot == 0 || slot > 6)
		return ~0u;

	return gene / EE_GENES_PER_NODE * 2 + (slot - 1) / 3;
}

static Ref* ee_place_ref(Genome* genome, u32 place, u32 node_count)
{
	if (place >= node_count * 2)
		return &genome->outputs[place - node_count * 2];

	return &genome->nodes[place / 2].inputs[place % 2];
}

static s32 ee_place_find(const u32* places, u32 count, u32 place)
{
	for (u32 p = 0; p < count; p++)
		if (places[p] == place)
			return (s32)p;

	return -1;
}

static u32 ee_evolver_places(Evolver* evolver, u32 c)
{
	const Journal* journal    = &evolver->journal[c];
	Genome*        genome     = &evolver->parent.genome;
	u32            node_count = evolver->node_count;
	u32            seen       = 0;
	u32            count      = 0;

	for (u32 t = 0; t < journal->count; t++)
	{
		u32 place = ee_gene_place(journal->edits[t].gene, node_count);

		if (place == ~0u || ee_place_find(evolver->places, seen, place) >= 0)
			continue;

		evolver->places[seen]    = place;
		evolver->place_old[seen] = journal->edits[t].old;
		seen                    += 1;
	}

	for (u32 p = 0; p < seen; p++)
	{
		if (ee_ref_equal(evolver->place_old[p], *ee_place_ref(genome, evolver->places[p], node_count)))
			continue;

		evolver->places[count]    = evolver->places[p];
		evolver->place_old[count] = evolver->place_old[p];
		count                    += 1;
	}

	return count;
}

static Ref ee_evolver_parent_ref(Evolver* evolver, u32 place)
{
	s32 p = ee_place_find(evolver->places, evolver->place_count, place);

	return p >= 0 ? evolver->place_old[p] : *ee_place_ref(&evolver->parent.genome, place, evolver->node_count);
}

static u32 ee_evolver_mark(Evolver* evolver, u32 c, Fitness* fitness)
{
	const Task* task       = evolver->task;
	const u8*   known      = evolver->parent.active;
	Genome*     genome     = &evolver->parent.genome;
	u8*         active     = evolver->children[c].active;
	u8*         fresh      = evolver->fresh[c];
	u16*        users      = evolver->child_users[c];
	u32*        places     = evolver->places;
	u32*        stack      = evolver->stack;
	u32*        drop       = evolver->drop;
	u32         n          = task->input_count;
	u32         node_count = evolver->node_count;
	u32         gate_cost  = evolver->shapes[EE_GATE].cost;
	u32         count      = ee_evolver_places(evolver, c);
	u32         lo         = node_count;
	u32         pushed     = 0;
	u32         dropped    = 0;

	evolver->place_count = count;

	memcpy(active, known, node_count * sizeof(u8));
	memcpy(users, evolver->users, node_count * sizeof(u16));

	fitness->active_count = evolver->parent.fitness.active_count;
	fitness->cost         = evolver->parent.fitness.cost;

	for (u32 p = 0; p < count; p++)
	{
		u32 place = places[p];
		u32 owner = place / 2;

		if (place >= node_count * 2)
		{
			evolver->outputs_changed[place - node_count * 2] = 1;
			continue;
		}

		if ((fresh[owner] & 2) != 0)
			continue;

		fresh[owner] |= 2;

		if (!known[owner])
			continue;

		Ref a = ee_evolver_parent_ref(evolver, owner * 2);
		Ref b = ee_evolver_parent_ref(evolver, owner * 2 + 1);

		fitness->cost += ee_gate_node_cost(task, &genome->nodes[owner], gate_cost) - ee_gate_cost(ee_gate_resolve(task, a), ee_gate_resolve(task, b), gate_cost);
		lo             = owner < lo ? owner : lo;
	}

	for (u32 p = 0; p < count; p++)
	{
		Ref old = evolver->place_old[p];

		if (places[p] < node_count * 2 && !known[places[p] / 2])
			continue;

		if (ee_gene_node(old, n) && --users[old.id - n] == 0)
			drop[dropped++] = old.id - n;
	}

	for (u32 p = 0; p < count; p++)
	{
		Ref now = *ee_place_ref(genome, places[p], node_count);

		if (places[p] < node_count * 2 && !known[places[p] / 2])
			continue;

		if (ee_gene_node(now, n) && users[now.id - n]++ == 0 && !active[now.id - n])
		{
			active[now.id - n] = 1;
			stack[pushed++]    = now.id - n;
		}

		while (pushed > 0)
		{
			u32         i    = stack[--pushed];
			const Node* node = &genome->nodes[i];

			fitness->active_count += 1;
			fitness->cost         += ee_gate_node_cost(task, node, gate_cost);
			lo                     = i < lo ? i : lo;

			for (u32 k = 0; k < 2; k++)
			{
				Ref ref = node->inputs[k];

				if (ee_gene_node(ref, n) && users[ref.id - n]++ == 0 && !active[ref.id - n])
				{
					active[ref.id - n] = 1;
					stack[pushed++]    = ref.id - n;
				}
			}
		}
	}

	while (dropped > 0)
	{
		u32 i = drop[--dropped];

		if (users[i] != 0 || !active[i])
			continue;

		const Node* node = &genome->nodes[i];

		active[i]              = 0;
		fitness->active_count -= 1;
		fitness->cost         -= ee_gate_node_cost(task, node, gate_cost);

		for (u32 k = 0; k < 2; k++)
		{
			Ref ref = node->inputs[k];

			if (ee_gene_node(ref, n) && --users[ref.id - n] == 0)
				drop[dropped++] = ref.id - n;
		}
	}

	return lo;
}

static bool ee_fresh(const u8* fresh, Ref ref, u32 input_count)
{
	return ee_gene_node(ref, input_count) && (fresh[ref.id - input_count] & 1) != 0;
}

static const u64* ee_cached_column(const Evolver* evolver, const u8* fresh, const u64* own, Ref ref)
{
	u32 n = evolver->task->input_count;

	if (ee_fresh(fresh, ref, n))
		return own + (size_t)(ref.id - n) * evolver->task->words;

	return ee_gate_column(evolver->task, evolver->columns, ref);
}

static Fitness ee_evolver_child(Evolver* evolver, u32 c)
{
	const Task*   task       = evolver->task;
	const Genome* genome     = &evolver->parent.genome;
	const u8*     known      = evolver->parent.active;
	const u8*     active     = evolver->children[c].active;
	u8*           fresh      = evolver->fresh[c];
	u32*          list       = evolver->fresh_list[c];
	u64*          own        = evolver->scratch[c];
	u32*          errors     = evolver->child_errors[c];
	u32           n          = task->input_count;
	u32           words      = task->words;
	u32           node_count = evolver->node_count;
	u32           count      = 0;
	u64           invert     = EE_COST_AIG ? 0 : ~0ull;
	Fitness       fitness    = { 0 };

	assert(evolver->cached);
	assert(evolver->fresh_count[c] == 0);

	u32 lo = ee_evolver_mark(evolver, c, &fitness);

	for (u32 base = lo - lo % 32; base < node_count; base += 32)
	{
		u32 mask = ee_kernel_mask(active + base, node_count - base < 32 ? node_count - base : 32);

		if (base < lo)
			mask &= ~0u << (lo - base);

		for (; mask != 0; mask &= mask - 1)
		{
			u32 i = base + _tzcnt_u32(mask);
			Ref a = genome->nodes[i].inputs[0];
			Ref b = genome->nodes[i].inputs[1];

			if (known[i] && (fresh[i] & 2) == 0 && !ee_fresh(fresh, a, n) && !ee_fresh(fresh, b, n))
				continue;

			Ref ra = ee_gate_resolve(task, a);
			Ref rb = ee_gate_resolve(task, b);

			if (ee_kernel_gate(own + (size_t)i * words, ee_cached_column(evolver, fresh, own, ra), ee_cached_column(evolver, fresh, own, rb), ra.inverted ? ~0ull : 0, rb.inverted ? ~0ull : 0, invert, known[i] ? evolver->columns + (size_t)i * words : NULL, words))
			{
				fresh[i]     |= 1;
				list[count++] = i;
			}
		}
	}

	evolver->fresh_count[c] = count;

	for (u32 j = 0; j < task->output_bits; j++)
	{
		Ref gene = genome->outputs[j];

		if (!evolver->outputs_changed[j] && !ee_fresh(fresh, gene, n))
			errors[j] = evolver->errors[j];
		else
		{
			Ref ref = ee_gate_resolve(task, gene);

			errors[j] = ee_kernel_errors(ee_cached_column(evolver, fresh, own, ref), task->targets + (size_t)j * words, ref.inverted ? ~0ull : 0, task->last_mask, words);
		}

		fitness.correct += task->rows - errors[j];
	}

	for (u32 p = 0; p < evolver->place_count; p++)
	{
		u32 place = evolver->places[p];

		if (place >= node_count * 2)
			evolver->outputs_changed[place - node_count * 2] = 0;
		else
			fresh[place / 2] &= 1;
	}

	return fitness;
}

static void ee_evolver_commit(Evolver* evolver, u32 c)
{
	u32  words = evolver->task->words;
	u16* users = evolver->users;

	assert(evolver->cached);

	for (u32 t = 0; t < evolver->fresh_count[c]; t++)
	{
		u32 i = evolver->fresh_list[c][t];

		memcpy(evolver->columns + (size_t)i * words, evolver->scratch[c] + (size_t)i * words, words * sizeof(u64));
	}

	memcpy(evolver->errors, evolver->child_errors[c], evolver->task->output_bits * sizeof(u32));

	evolver->users          = evolver->child_users[c];
	evolver->child_users[c] = users;
}

static void ee_evolver_sync(Evolver* evolver)
{
	if (!evolver->gates || evolver->cached)
		return;

	Fitness fitness = ee_evolver_evaluate(evolver, &evolver->parent);

	assert(fitness.correct == evolver->parent.fitness.correct && fitness.cost == evolver->parent.fitness.cost && fitness.active_count == evolver->parent.fitness.active_count);

	(void)fitness;
}

static void ee_evolver_forget(Evolver* evolver, u32 c)
{
	for (u32 t = 0; t < evolver->fresh_count[c]; t++)
		evolver->fresh[c][evolver->fresh_list[c][t]] = 0;

	evolver->fresh_count[c] = 0;
}

static void ee_evolver_clear(Evolver* evolver)
{
	for (u32 c = 0; c < EE_LAMBDA; c++)
		ee_evolver_forget(evolver, c);
}

static u32 ee_directed_node(Evolver* evolver)
{
	const Task*   task       = evolver->task;
	const Genome* genome     = &evolver->parent.genome;
	u8*           cone       = evolver->cone;
	u32*          list       = evolver->stack;
	u32           n          = task->input_count;
	u32           node_count = evolver->node_count;
	u32           count      = 0;

	memset(cone, 0, node_count * sizeof(u8));

	for (u32 j = 0; j < task->output_bits; j++)
		if (evolver->errors[j] > 0 && ee_gene_node(genome->outputs[j], n))
			cone[genome->outputs[j].id - n] = 1;

	for (u32 i = node_count; i-- > 0;)
	{
		if (!cone[i])
			continue;

		assert(evolver->parent.active[i]);

		list[count++] = i;

		for (u32 k = 0; k < 2; k++)
			if (ee_gene_node(genome->nodes[i].inputs[k], n))
				cone[genome->nodes[i].inputs[k].id - n] = 1;
	}

	return count == 0 ? ~0u : list[ee_rand_below(&evolver->rng, count)];
}

static void ee_directed_force(Evolver* evolver, u32 c, u32 gene, u32 value)
{
	Journal* journal    = &evolver->journal[c];
	Genome*  genome     = &evolver->parent.genome;
	u32      node_count = evolver->node_count;

	journal->count = 0;
	journal->saves = 0;

	ee_journal_note(journal, genome, gene, node_count);

	*ee_gene_ref(genome, gene, node_count) = ee_ref_flip(ee_ref(EE_REF_ZERO, 0, 0), value);

	ee_evolver_child(evolver, c);
	ee_journal_undo(journal, genome, node_count);

	journal->count = 0;
}

static void ee_slice_add(u64* sum, u32 bits, u64 value)
{
	for (u32 b = 0; b < bits && value != 0; b++)
	{
		u64 carry = sum[b] & value;

		sum[b] ^= value;
		value    = carry;
	}

	assert(value == 0);
}

static u32 ee_directed_need(Evolver* evolver, u32 gene)
{
	const Task* task  = evolver->task;
	u32         words = task->words;
	u32         count = 0;
	u32         bits  = 0;
	u32         cared = 0;
	const u64*  zero[EE_NET_MAX_OUTPUT_BITS];
	const u64*  one[EE_NET_MAX_OUTPUT_BITS];
	const u64*  target[EE_NET_MAX_OUTPUT_BITS];
	u64         flip[EE_NET_MAX_OUTPUT_BITS];

	assert(evolver->cached);
	assert((1u << EE_DIRECTED_SLICES) > EE_NET_MAX_OUTPUT_BITS);

	ee_directed_force(evolver, 0, gene, 0);
	ee_directed_force(evolver, 1, gene, 1);

	for (u32 j = 0; j < task->output_bits; j++)
	{
		Ref        ref = ee_gate_resolve(task, evolver->parent.genome.outputs[j]);
		const u64* a   = ee_cached_column(evolver, evolver->fresh[0], evolver->scratch[0], ref);
		const u64* b   = ee_cached_column(evolver, evolver->fresh[1], evolver->scratch[1], ref);

		if (a == b)
			continue;

		zero[count]   = a;
		one[count]    = b;
		target[count] = task->targets + (size_t)j * words;
		flip[count]   = ref.inverted ? ~0ull : 0;
		count        += 1;
	}

	while ((1u << bits) <= count)
		bits++;

	for (u32 w = 0; w < words; w++)
	{
		u64 more[EE_DIRECTED_SLICES] = { 0 };
		u64 less[EE_DIRECTED_SLICES] = { 0 };
		u64 above                    = 0;
		u64 below                    = 0;
		u64 equal                    = ~0ull;
		u64 mask                     = w + 1 == words ? task->last_mask : ~0ull;

		for (u32 r = 0; r < count; r++)
		{
			u64 e0 = zero[r][w] ^ flip[r] ^ target[r][w];
			u64 e1 = one[r][w] ^ flip[r] ^ target[r][w];

			ee_slice_add(more, bits, e0 & ~e1);
			ee_slice_add(less, bits, e1 & ~e0);
		}

		for (u32 b = bits; b-- > 0;)
		{
			above |= equal & more[b] & ~less[b];
			below |= equal & less[b] & ~more[b];
			equal &= ~(more[b] ^ less[b]);
		}

		evolver->want[w]  = above & mask;
		evolver->care[w]  = (above | below) & mask;
		cared            += ee_popcount_u64(evolver->care[w]);
	}

	ee_evolver_forget(evolver, 0);
	ee_evolver_forget(evolver, 1);

	return cared;
}

static Ref ee_directed_source(Evolver* evolver, u32 g, Ref current, u32 cared)
{
	const Task* task  = evolver->task;
	const u8*   known = evolver->parent.active;
	const u64*  want  = evolver->want;
	const u64*  care  = evolver->care;
	u32         n     = task->input_count;
	u32         words = task->words;
	u32         top   = 0;
	u32         ties  = 0;
	Ref         best  = current;

	for (u32 s = 0; s < n + g; s++)
	{
		if (s >= n && !known[s - n])
			continue;

		u32 width = s < n ? task->input_widths[s] : 1;

		for (u32 b = 0; b < width; b++)
		{
			Ref        ref    = ee_ref(s, 0, b);
			const u64* column = ee_gate_column(task, evolver->columns, ref);
			u32        match  = 0;

			for (u32 w = 0; w < words; w++)
				match += ee_popcount_u64(~(column[w] ^ want[w]) & care[w]);

			assert(match <= cared);

			for (u32 p = 0; p < 2; p++)
			{
				Ref option = ee_ref_flip(ref, p);
				u32 score  = p == 0 ? match : cared - match;

				if (ee_ref_equal(option, current) || score < top)
					continue;

				if (score > top)
				{
					top  = score;
					ties = 0;
				}

				ties += 1;

				if (ee_rand_below(&evolver->rng, ties) == 0)
					best = option;
			}
		}
	}

	return best;
}

static bool ee_directed_pick(Evolver* evolver, u32* gene, Ref* ref)
{
	const Task* task = evolver->task;
	u32         g    = ee_directed_node(evolver);

	if (g == ~0u)
		return false;

	*gene = g * EE_GENES_PER_NODE + 1 + 3 * ee_rand_below(&evolver->rng, 2);

	u32 cared = ee_directed_need(evolver, *gene);

	if (cared == 0)
		return false;

	Ref current = ee_gate_resolve(task, *ee_gene_ref(&evolver->parent.genome, *gene, evolver->node_count));

	*ref = ee_directed_source(evolver, g, current, cared);

	assert(ref->id < task->input_count + g);
	assert(!ee_ref_equal(*ref, current));

	return true;
}

static void ee_shrink_force(Evolver* evolver, u32 c, u32 g, u32 value)
{
	Journal* journal    = &evolver->journal[c];
	Genome*  genome     = &evolver->parent.genome;
	u32      node_count = evolver->node_count;
	Ref      fixed      = ee_ref_flip(ee_ref(EE_REF_ZERO, 0, 0), value ^ (EE_COST_AIG ? 0u : 1u));

	journal->count = 0;
	journal->saves = 0;

	for (u32 k = 0; k < 2; k++)
	{
		ee_journal_note(journal, genome, g * EE_GENES_PER_NODE + 1 + 3 * k, node_count);

		genome->nodes[g].inputs[k] = fixed;
	}

	ee_evolver_child(evolver, c);
	ee_journal_undo(journal, genome, node_count);

	journal->count = 0;
}

static void ee_shrink_care(Evolver* evolver, u32 g)
{
	const Task* task  = evolver->task;
	const u64*  cg    = evolver->columns + (size_t)g * task->words;
	u32         words = task->words;

	assert(evolver->cached);

	ee_shrink_force(evolver, 0, g, 0);
	ee_shrink_force(evolver, 1, g, 1);

	memset(evolver->care, 0, (size_t)words * sizeof(u64));

	for (u32 j = 0; j < task->output_bits; j++)
	{
		Ref        ref = ee_gate_resolve(task, evolver->parent.genome.outputs[j]);
		const u64* a   = ee_cached_column(evolver, evolver->fresh[0], evolver->scratch[0], ref);
		const u64* b   = ee_cached_column(evolver, evolver->fresh[1], evolver->scratch[1], ref);

		if (a == b)
			continue;

		for (u32 w = 0; w < words; w++)
			evolver->care[w] |= a[w] ^ b[w];
	}

	evolver->care[words - 1] &= task->last_mask;

	for (u32 w = 0; w < words; w++)
		evolver->want[w] = cg[w] & evolver->care[w];

	ee_evolver_forget(evolver, 0);
	ee_evolver_forget(evolver, 1);
}

static u32 ee_shrink_deref(Evolver* evolver, u32 i)
{
	const Node* node  = &evolver->parent.genome.nodes[i];
	u32         n     = evolver->task->input_count;
	u32         count = 1;

	evolver->shrink_freed[i] = evolver->shrink_mark;

	for (u32 k = 0; k < 2; k++)
	{
		Ref ref = node->inputs[k];

		if (!ee_gene_node(ref, n))
			continue;

		assert(evolver->shrink_refs[ref.id - n] > 0);

		if (--evolver->shrink_refs[ref.id - n] == 0)
			count += ee_shrink_deref(evolver, ref.id - n);
	}

	return count;
}

static u32 ee_shrink_keep(Evolver* evolver, Ref ref)
{
	u32 n = evolver->task->input_count;

	if (!ee_gene_node(ref, n))
		return 0;

	u32 i = ref.id - n;

	if (evolver->shrink_freed[i] != evolver->shrink_mark || evolver->shrink_kept[i] == evolver->shrink_stamp)
		return 0;

	evolver->shrink_kept[i] = evolver->shrink_stamp;

	return 1 + ee_shrink_keep(evolver, evolver->parent.genome.nodes[i].inputs[0]) + ee_shrink_keep(evolver, evolver->parent.genome.nodes[i].inputs[1]);
}

static void ee_shrink_candidate(Evolver* evolver, u32 g, Ref ref, u32 freed, ShrinkBest* best)
{
	const Task* task  = evolver->task;
	const u64*  cg    = evolver->columns + (size_t)g * task->words;
	const u64*  col   = ee_gate_column(task, evolver->columns, ref);
	const u64*  care  = evolver->care;
	const u64*  on    = evolver->want;
	u32         n     = task->input_count;
	u32         words = task->words;
	u64         d0    = 0;
	u64         d1    = 0;
	u64         c0    = 0;
	u64         c1    = 0;

	for (u32 w = 0; w < words && (d0 == 0 || d1 == 0 || c0 == 0 || c1 == 0); w++)
	{
		d0 |= (col[w] ^ cg[w]) & care[w];
		d1 |= ~(col[w] ^ cg[w]) & care[w];
		c0 |= ~col[w] & on[w];
		c1 |= col[w] & on[w];
	}

	for (u32 p = 0; p < 2; p++)
	{
		Ref option = ee_ref_flip(ref, p);

		if ((p == 0 ? d0 : d1) == 0)
		{
			evolver->shrink_stamp += 1;

			s32 gain = (s32)freed - (s32)ee_shrink_keep(evolver, ref);

			if (gain > best->gain)
			{
				best->gain = gain;
				best->a    = option;
				best->pair = false;
			}

			continue;
		}

		if (ref.id == EE_REF_ZERO || (p == 0 ? c0 : c1) != 0 || freed < 2 || best->count == EE_SHRINK_LITERALS || (ref.id >= n && ref.id - n >= g))
			continue;

		evolver->shrink_lits[best->count++] = option;
	}
}

static void ee_shrink_pairs(Evolver* evolver, u32 freed, ShrinkBest* best)
{
	const Task* task  = evolver->task;
	const u64*  care  = evolver->care;
	const u64*  on    = evolver->want;
	u32         words = task->words;

	for (u32 x = 0; x < best->count && best->gain + 1 < (s32)freed; x++)
	{
		Ref        a  = evolver->shrink_lits[x];
		const u64* ca = ee_gate_column(task, evolver->columns, a);
		u64        xa = a.inverted ? ~0ull : 0;

		for (u32 y = x + 1; y < best->count; y++)
		{
			Ref        b    = evolver->shrink_lits[y];
			const u64* cb   = ee_gate_column(task, evolver->columns, b);
			u64        xb   = b.inverted ? ~0ull : 0;
			bool       fits = !ee_ref_same(a, b);

			for (u32 w = 0; w < words && fits; w++)
				fits = ((ca[w] ^ xa) & (cb[w] ^ xb) & care[w] & ~on[w]) == 0;

			if (!fits)
				continue;

			evolver->shrink_stamp += 1;

			u32 keep = ee_shrink_keep(evolver, a);

			keep += ee_shrink_keep(evolver, b);

			s32 gain = (s32)freed - 1 - (s32)keep;

			if (gain > best->gain)
			{
				best->gain = gain;
				best->a    = a;
				best->b    = b;
				best->pair = true;
			}
		}
	}
}

static bool ee_shrink_pick(Evolver* evolver)
{
	const Task*   task       = evolver->task;
	const Genome* genome     = &evolver->parent.genome;
	const u8*     known      = evolver->parent.active;
	u32*          list       = evolver->stack;
	u32           n          = task->input_count;
	u32           node_count = evolver->node_count;
	u32           count      = 0;
	u32           limit      = node_count;
	ShrinkBest    best       = { 0 };

	assert(evolver->cached && evolver->parent.fitness.correct == evolver->max_correct);

	for (u32 i = 0; i < node_count; i++)
		if (known[i])
			list[count++] = i;

	if (count == 0)
		return false;

	u32 g = list[ee_rand_below(&evolver->rng, count)];

	for (u32 i = g + 1; i < node_count && limit == node_count; i++)
		for (u32 k = 0; known[i] && k < 2; k++)
			if (ee_gene_node(genome->nodes[i].inputs[k], n) && genome->nodes[i].inputs[k].id - n == g)
				limit = i;

	ee_shrink_care(evolver, g);

	memcpy(evolver->shrink_refs, evolver->users, node_count * sizeof(u16));

	evolver->shrink_mark += 1;

	u32 freed = ee_shrink_deref(evolver, g);

	ee_shrink_candidate(evolver, g, ee_ref(EE_REF_ZERO, 0, 0), freed, &best);

	for (u32 s = 0; s < n + limit; s++)
	{
		if (s >= n && (!known[s - n] || s - n == g))
			continue;

		u32 width = s < n ? task->input_widths[s] : 1;

		for (u32 b = 0; b < width; b++)
			ee_shrink_candidate(evolver, g, ee_ref(s, 0, b), freed, &best);
	}

	ee_shrink_pairs(evolver, freed, &best);

	if (best.gain <= 0)
		return false;

	evolver->shrink_count = 0;

	if (best.pair)
	{
		assert(best.a.id == EE_REF_ZERO || best.a.id < n + g);
		assert(best.b.id == EE_REF_ZERO || best.b.id < n + g);

		for (u32 k = 0; k < 2; k++)
		{
			evolver->shrink_genes[evolver->shrink_count] = g * EE_GENES_PER_NODE + 1 + 3 * k;
			evolver->shrink_edits[evolver->shrink_count] = k == 0 ? best.a : best.b;
			evolver->shrink_count                       += 1;
		}

		return true;
	}

	assert(best.a.id == EE_REF_ZERO || best.a.id < n + limit);

	for (u32 i = g + 1; i < node_count; i++)
	{
		for (u32 k = 0; known[i] && k < 2; k++)
		{
			Ref ref = genome->nodes[i].inputs[k];

			if (!ee_gene_node(ref, n) || ref.id - n != g)
				continue;

			evolver->shrink_genes[evolver->shrink_count] = i * EE_GENES_PER_NODE + 1 + 3 * k;
			evolver->shrink_edits[evolver->shrink_count] = ee_ref_flip(best.a, ref.inverted);
			evolver->shrink_count                       += 1;
		}
	}

	for (u32 j = 0; j < task->output_bits; j++)
	{
		Ref ref = genome->outputs[j];

		if (!ee_gene_node(ref, n) || ref.id - n != g)
			continue;

		evolver->shrink_genes[evolver->shrink_count] = node_count * EE_GENES_PER_NODE + j * EE_GENES_PER_OUTPUT;
		evolver->shrink_edits[evolver->shrink_count] = ee_ref_flip(best.a, ref.inverted);
		evolver->shrink_count                       += 1;
	}

	assert(evolver->shrink_count > 0);

	return true;
}

static void ee_evolver_reset(Evolver* evolver)
{
	evolver->cached = false;
}

static void ee_evolver_init(Evolver* evolver, const Task* task, const Library* library, u32 first, u32 allowed, u32 node_count, u64 seed, const Netlist* start, bool verbose)
{
	u32 output_bits = task->output_bits;

	assert(evolver != NULL);
	assert(first < allowed && allowed <= library->count);

	memset(evolver, 0, sizeof(*evolver));

	evolver->first       = first;
	evolver->task        = task;
	evolver->library     = library;
	evolver->allowed     = allowed;
	evolver->node_count  = node_count;
	evolver->max_correct = output_bits * task->rows;
	evolver->verbose     = verbose;
	evolver->rng         = seed;
	evolver->explore     = false;
	evolver->parent      = ee_individual_new(node_count, output_bits);
	evolver->shapes      = ee_shapes_new(library);
	evolver->gates       = EE_FAST_GATES && first == EE_GATE && allowed == EE_GATE + 1;

	ee_stats_weigh(&evolver->stats, first, allowed);
	ee_evolver_buffers(evolver);

	for (u32 c = 0; c < EE_LAMBDA; c++)
	{
		evolver->children[c].active = (u8*)calloc(node_count, sizeof(u8));
		evolver->fresh[c]           = (u8*)calloc(node_count, sizeof(u8));
		evolver->fresh_list[c]      = (u32*)calloc(node_count, sizeof(u32));

		assert(evolver->children[c].active != NULL && evolver->fresh[c] != NULL && evolver->fresh_list[c] != NULL);

		if (!evolver->gates)
			evolver->children[c].genome = ee_genome_new(node_count, output_bits);
	}

	if (evolver->gates)
	{
		u32 places = node_count * 2 + EE_NET_MAX_OUTPUT_BITS;

		evolver->users     = (u16*)calloc(node_count, sizeof(u16));
		evolver->cone      = (u8*)calloc(node_count, sizeof(u8));
		evolver->stack     = (u32*)calloc(node_count, sizeof(u32));
		evolver->drop      = (u32*)calloc((size_t)node_count * 2 + places, sizeof(u32));
		evolver->places    = (u32*)calloc(places, sizeof(u32));
		evolver->place_old = (Ref*)calloc(places, sizeof(Ref));

		assert(evolver->users != NULL && evolver->cone != NULL && evolver->stack != NULL && evolver->drop != NULL && evolver->places != NULL && evolver->place_old != NULL);

		evolver->shrink_refs  = (u16*)calloc(node_count, sizeof(u16));
		evolver->shrink_freed = (u32*)calloc(node_count, sizeof(u32));
		evolver->shrink_kept  = (u32*)calloc(node_count, sizeof(u32));
		evolver->shrink_places = places;
		evolver->shrink_genes  = (u32*)calloc((size_t)places * EE_LAMBDA, sizeof(u32));
		evolver->shrink_edits  = (Ref*)calloc((size_t)places * EE_LAMBDA, sizeof(Ref));

		assert(evolver->shrink_refs != NULL && evolver->shrink_freed != NULL && evolver->shrink_kept != NULL && evolver->shrink_genes != NULL && evolver->shrink_edits != NULL);

		for (u32 c = 0; c < EE_LAMBDA; c++)
		{
			evolver->child_users[c] = (u16*)calloc(node_count, sizeof(u16));

			assert(evolver->child_users[c] != NULL);
		}
	}

	if (start != NULL)
	{
		assert(start->input_count  == task->input_count);
		assert(start->output_count == output_bits);

		ee_net_to_genome(start, library, &evolver->parent.genome, node_count, first, allowed, &evolver->rng);
	}
	else
		ee_genome_randomize(&evolver->parent.genome, task->input_count, node_count, output_bits, first, allowed, &evolver->rng);

	if (EE_STICKY_INPUTS && !evolver->gates)
		ee_genome_virgin(&evolver->parent.genome, node_count, library);

	evolver->parent.fitness = ee_evolver_evaluate(evolver, &evolver->parent);
	evolver->solved_at      = evolver->parent.fitness.correct == evolver->max_correct ? 0 : EE_NOT_SOLVED;
	evolver->best           = ee_individual_new(node_count, output_bits);

	ee_individual_copy(&evolver->best, &evolver->parent, node_count, output_bits);
}

static u32 ee_evolver_hide(Evolver* evolver, f64 rate, u64 seed, bool fresh)
{
	const Library* library = evolver->library;
	u64            rng     = seed;
	u32            hidden  = ee_hide_modules(&evolver->stats, library, evolver->first, evolver->allowed, rate, &rng);

	ee_stats_weigh(&evolver->stats, evolver->first, evolver->allowed);

	if (!fresh)
		return hidden;

	for (u32 i = 0; i < evolver->node_count; i++)
	{
		Node* node = &evolver->parent.genome.nodes[i];

		if (!evolver->stats.hidden[node->function_index])
			continue;

		u32 old_arity = library->modules[node->function_index].input_count;

		node->function_index = (u8)ee_pick_module(&evolver->stats, evolver->first, evolver->allowed, node->function_index, &rng);

		ee_inherit_inputs(node, old_arity, library->modules[node->function_index].input_count, evolver->task->input_count + i, &rng);
	}

	ee_evolver_reset(evolver);

	evolver->parent.fitness = ee_evolver_evaluate(evolver, &evolver->parent);

	ee_individual_copy(&evolver->best, &evolver->parent, evolver->node_count, evolver->task->output_bits);

	evolver->solved_at = evolver->best.fitness.correct == evolver->max_correct ? 0 : EE_NOT_SOLVED;

	return hidden;
}

static u64 ee_kick_threshold(const Evolver* evolver, f64 c)
{
	if (evolver->gap <= 0.0)
		return EE_KICK_START;

	f64 limit = c * evolver->gap;

	return limit < EE_KICK_MIN ? EE_KICK_MIN : limit > EE_KICK_MAX ? EE_KICK_MAX : (u64)limit;
}

static bool ee_evolver_track(Evolver* evolver, u64 generation)
{
	if (!ee_fitness_better(evolver->parent.fitness, evolver->best.fitness))
		return false;

	f64 gap = (f64)(generation - evolver->best_at);

	evolver->gap         = evolver->gap <= 0.0 ? gap : (1.0 - EE_KICK_ALPHA) * evolver->gap + EE_KICK_ALPHA * gap;
	evolver->best_at     = generation;
	evolver->quiet_since = generation;
	evolver->rescues    += evolver->fails > 0 && (!EE_HONEST_COUNTERS || evolver->kick_solved);
	evolver->fails       = 0;

	if (evolver->parent.fitness.correct > evolver->best.fitness.correct)
		evolver->fan_since = generation;

	if (evolver->fan_mark > 0 && evolver->parent.fitness.correct > evolver->fan_mark)
	{
		evolver->fan_gains += 1;
		evolver->fan_mark   = 0;
	}

	ee_individual_copy(&evolver->best, &evolver->parent, evolver->node_count, evolver->task->output_bits);

	if (evolver->solved_at == EE_NOT_SOLVED && evolver->best.fitness.correct == evolver->max_correct)
		evolver->solved_at = generation;

	return true;
}

static void ee_evolver_perturb(Evolver* evolver, f64 fraction)
{
	ee_individual_copy(&evolver->parent, &evolver->best, evolver->node_count, evolver->task->output_bits);
	ee_island_kick(&evolver->parent.genome, evolver->parent.active, evolver->task, evolver->node_count, evolver->library, evolver->first, evolver->allowed, &evolver->stats, fraction, &evolver->rng);
	ee_evolver_reset(evolver);

	evolver->parent.fitness = ee_evolver_evaluate(evolver, &evolver->parent);
}

static void ee_evolver_settle(Evolver* evolver, u64 generation, bool rotation)
{
	ee_individual_copy(&evolver->parent, &evolver->best, evolver->node_count, evolver->task->output_bits);
	ee_evolver_reset(evolver);

	evolver->debt        = false;
	evolver->debt_used   = false;
	evolver->quiet_since = generation;
	evolver->returned   += !rotation || !EE_HONEST_COUNTERS;
	evolver->rotated    += rotation && EE_HONEST_COUNTERS;
}

static void ee_evolver_explore(Evolver* evolver, bool explore)
{
	if (explore && evolver->debt)
		ee_evolver_settle(evolver, evolver->generation, true);

	if (explore && !evolver->explore)
		evolver->quiet_since = evolver->generation;

	evolver->explore = explore;
}

static void ee_evolver_kick(Evolver* evolver, u64 generation)
{
	f64 fraction = EE_KICK_P0 * (f64)(1u << (evolver->fails < 8 ? evolver->fails : 8));

	evolver->kick_solved = evolver->best.fitness.correct == evolver->max_correct;

	ee_evolver_perturb(evolver, fraction < EE_KICK_PMAX ? fraction : EE_KICK_PMAX);

	evolver->quiet_since = generation;
	evolver->fails      += 1;
	evolver->kicks      += 1;
}

static void ee_evolver_run(Evolver* evolver, u64 generations, EvolveHook hook, void* user)
{
	const Task* task        = evolver->task;
	u32         node_count  = evolver->node_count;
	u32         max_correct = evolver->max_correct;

	if (!evolver->started)
	{
		evolver->started = true;

		if (evolver->verbose)
			ee_report(0, evolver->best.fitness, max_correct);

		if (hook != NULL)
			hook(user, 0, &evolver->best, node_count, true);
	}

	u64 last = evolver->generation + generations;

	ee_stats_weigh(&evolver->stats, evolver->first, evolver->allowed);

	while (evolver->generation < last)
	{
		u64         generation = ++evolver->generation;
		Individual* children   = evolver->children;
		u32         best       = 0;
		u32         directed   = EE_LAMBDA;
		u32         gene       = 0;
		Ref         source     = ee_ref(EE_REF_ZERO, 0, 0);
		bool        shrink     = false;
		s32         chosen[EE_LAMBDA];
		bool        aimed[EE_LAMBDA] = { false };
		u32         genes[EE_LAMBDA];
		Ref         sources[EE_LAMBDA];

		ee_evolver_sync(evolver);

		if (EE_DIRECTED && EE_DIRECTED_ALL && evolver->gates && evolver->parent.fitness.correct < max_correct)
		{
			for (u32 c = 0; c < EE_LAMBDA; c += EE_DIRECTED_ALL == 2 ? 2 : 1)
			{
				aimed[c]          = ee_directed_pick(evolver, &genes[c], &sources[c]);
				evolver->directs += aimed[c];
			}
		}
		else if (EE_DIRECTED && EE_DIRECTED_RATE > 0.0 && evolver->gates && evolver->parent.fitness.correct < max_correct && ee_rand_unit(&evolver->rng) < EE_DIRECTED_RATE && ee_directed_pick(evolver, &gene, &source))
		{
			directed          = ee_rand_below(&evolver->rng, EE_LAMBDA);
			evolver->directs += 1;
		}
		else if (EE_RESUB_MUTATION && EE_RESUB_ALL && evolver->gates && evolver->parent.fitness.correct == max_correct)
		{
			u32 places = evolver->shrink_places;

			shrink = true;

			for (u32 c = EE_LAMBDA; c-- > 0;)
			{
				if (EE_RESUB_ALL == 2 && c % 2 == 1)
					continue;

				aimed[c]                   = ee_shrink_pick(evolver);
				evolver->shrink_counts[c]  = aimed[c] ? evolver->shrink_count : 0;
				evolver->resubs           += aimed[c];

				if (aimed[c] && c > 0)
				{
					memcpy(evolver->shrink_genes + (size_t)c * places, evolver->shrink_genes, evolver->shrink_count * sizeof(u32));
					memcpy(evolver->shrink_edits + (size_t)c * places, evolver->shrink_edits, evolver->shrink_count * sizeof(Ref));
				}
			}
		}
		else if (EE_RESUB_MUTATION && EE_RESUB_RATE > 0.0 && evolver->gates && evolver->parent.fitness.correct == max_correct && ee_rand_unit(&evolver->rng) < EE_RESUB_RATE && ee_shrink_pick(evolver))
		{
			directed         = ee_rand_below(&evolver->rng, EE_LAMBDA);
			shrink           = true;
			evolver->resubs += 1;
		}

		for (u32 c = 0; c < EE_LAMBDA; c++)
		{
			Individual* child   = &children[c];
			Journal*    journal = evolver->gates ? &evolver->journal[c] : NULL;
			Genome*     genome  = evolver->gates ? &evolver->parent.genome : &child->genome;

			if (journal != NULL)
			{
				journal->count = 0;
				journal->saves = 0;
			}
			else
				ee_genome_copy(genome, &evolver->parent.genome, node_count, task->output_bits);

			if ((c == directed || aimed[c]) && shrink)
			{
				u32        edits = aimed[c] ? evolver->shrink_counts[c] : evolver->shrink_count;
				const u32* where = evolver->shrink_genes + (aimed[c] ? (size_t)c * evolver->shrink_places : 0);
				const Ref* what  = evolver->shrink_edits + (aimed[c] ? (size_t)c * evolver->shrink_places : 0);

				for (u32 e = 0; e < edits; e++)
				{
					ee_journal_note(journal, genome, where[e], node_count);

					*ee_gene_ref(genome, where[e], node_count) = what[e];
				}

				chosen[c] = -1;
			}
			else if (c == directed || aimed[c])
			{
				u32 g = aimed[c] ? genes[c] : gene;

				ee_journal_note(journal, genome, g, node_count);

				*ee_gene_ref(genome, g, node_count) = aimed[c] ? sources[c] : source;
				chosen[c]                           = -1;
			}
			else
				chosen[c] = ee_mutate_active(genome, evolver->parent.active, task, node_count, evolver->shapes, evolver->first, evolver->allowed, &evolver->stats, evolver->gates, journal, &evolver->rng);

			if (c % 2 == 1 && c != directed && !aimed[c])
			{
				f64 wrong = 1.0 - (f64)evolver->parent.fitness.correct / max_correct;
				f64 rate  = EE_STEP_START * wrong;
				u32 steps = (u32)(rate * evolver->parent.fitness.active_count + 0.5);

				for (u32 s = 1; s < steps; s++)
					ee_mutate_active(genome, evolver->parent.active, task, node_count, evolver->shapes, evolver->first, evolver->allowed, &evolver->stats, evolver->gates, journal, &evolver->rng);

				chosen[c] = steps > 1 ? -1 : chosen[c];
			}

			if (evolver->gates)
				child->fitness = ee_evolver_child(evolver, c);
			else
				child->fitness = ee_evaluate(genome, child->active, evolver->values, task, node_count, evolver->library, evolver->shapes);

			assert(!shrink || (c != directed && !aimed[c]) || child->fitness.correct == max_correct);

			if (journal != NULL)
				ee_journal_undo(journal, genome, node_count);

			if (!ee_fitness_better(children[best].fitness, child->fitness))
				best = c;
		}

		bool improved = false;
		bool lawful   = ee_fitness_accept(children[best].fitness, evolver->parent.fitness, max_correct, evolver->cost_cap);
		bool credit   = false;

		bool aimed_best = best == directed || aimed[best];

		if (aimed_best && !shrink && children[best].fitness.correct > evolver->parent.fitness.correct)
			evolver->direct_gains += 1;

		if (!lawful && evolver->debt)
		{
			u64 limit = EE_DEBT_START + EE_DEBT_STEP * ((generation - evolver->debt_since) / EE_DEBT_THETA);
			u64 child = ee_fitness_penalty(children[best].fitness, max_correct);
			u64 floor = ee_fitness_penalty(evolver->best.fitness, max_correct);

			limit  = limit < EE_DEBT_MAX ? limit : EE_DEBT_MAX;
			credit = child <= ee_fitness_penalty(evolver->parent.fitness, max_correct) + limit && child <= floor + EE_DEBT_MAX;

			if (credit && child > floor && child - floor > evolver->debt_depth)
				evolver->debt_depth = child - floor;
		}

		for (u32 c = 0; c < EE_LAMBDA; c++)
		{
			if (chosen[c] < 0)
				continue;

			bool win = c == best && lawful && (!EE_WEIGHT_STRICT || ee_fitness_better(children[best].fitness, evolver->parent.fitness));

			evolver->stats.tries[chosen[c]] += 1;
			evolver->stats.wins[chosen[c]]  += win ? 1 : 0;
		}

		if (aimed_best && !shrink && (lawful || credit))
			evolver->direct_accepted += 1;

		if (aimed_best && shrink && lawful)
		{
			evolver->resub_accepted += 1;
			evolver->resub_gains    += ee_fitness_better(children[best].fitness, evolver->parent.fitness);
		}

		if (credit && !lawful)
		{
			evolver->debt_used   = true;
			evolver->debt_spent += 1;
		}

		if (!evolver->gates)
			ee_stats_weigh(&evolver->stats, evolver->first, evolver->allowed);

		if (lawful || credit)
		{
			Fitness previous = evolver->parent.fitness;
			u8*     active   = evolver->parent.active;

			if (evolver->gates)
			{
				ee_journal_redo(&evolver->journal[best], &evolver->parent.genome, node_count);
				ee_evolver_commit(evolver, best);
			}
			else
			{
				Genome genome = evolver->parent.genome;

				evolver->parent.genome = children[best].genome;
				children[best].genome  = genome;
			}

			evolver->parent.active  = children[best].active;
			evolver->parent.fitness = children[best].fitness;
			children[best].active   = active;
			improved                = ee_evolver_track(evolver, generation);

			bool progress = ee_fitness_better(evolver->parent.fitness, previous) && (!EE_FREE_COST || previous.correct == max_correct || evolver->parent.fitness.correct > previous.correct);

			if (!evolver->debt && progress)
				evolver->quiet_since = generation;

			if (improved && evolver->debt)
			{
				evolver->repaid    += !EE_HONEST_COUNTERS || evolver->debt_used;
				evolver->debt       = false;
				evolver->debt_used  = false;
			}
		}

		ee_evolver_clear(evolver);
		if (evolver->debt && generation - evolver->debt_since > EE_DEBT_TERM)
			ee_evolver_settle(evolver, generation, false);

		if (EE_DEBT_MAX > 0 && !evolver->explore && !evolver->debt && generation - evolver->quiet_since > ee_kick_threshold(evolver, EE_DEBT_C) / 2)
		{
			evolver->debt       = true;
			evolver->debt_used  = false;
			evolver->debt_since = generation;
			evolver->debts     += 1;
		}

		if (EE_KICK_C > 0.0 && evolver->explore && generation - evolver->quiet_since > ee_kick_threshold(evolver, EE_KICK_C))
			ee_evolver_kick(evolver, generation);

		if (evolver->verbose && improved)
			ee_report(generation, evolver->best.fitness, max_correct);

		if (hook != NULL)
			hook(user, generation, &evolver->best, node_count, improved);
	}
}

static void ee_evolver_adopt(Evolver* dst, const Evolver* src, f64 noise)
{
	assert(dst->node_count == src->node_count);
	assert(dst->task       == src->task);

	ee_individual_copy(&dst->best, &src->best, dst->node_count, dst->task->output_bits);
	ee_individual_copy(&dst->parent, &src->best, dst->node_count, dst->task->output_bits);
	ee_evolver_reset(dst);

	dst->best_at     = dst->generation;
	dst->quiet_since = dst->generation;
	dst->fails       = 0;
	dst->debt        = false;

	if (noise > 0.0)
		ee_evolver_perturb(dst, noise);

	if (dst->solved_at == EE_NOT_SOLVED && dst->best.fitness.correct == dst->max_correct)
		dst->solved_at = dst->generation;

	dst->debt_used = false;
}

static u32 ee_evolver_fanout(Evolver* dst, const Evolver* src, u32 target)
{
	assert(dst != src && dst->gates);

	ee_evolver_adopt(dst, src, 0.0);

	dst->parent.fitness = ee_evolver_evaluate(dst, &dst->parent);

	u32 size = ee_output_cone_kick(&dst->parent.genome, dst->parent.active, dst->task, dst->node_count, dst->library, dst->first, dst->allowed, &dst->stats, dst->errors, target, dst->cone, &dst->rng);

	ee_evolver_reset(dst);

	dst->parent.fitness  = ee_evolver_evaluate(dst, &dst->parent);
	dst->fan_since       = dst->generation;
	dst->fan_mark        = dst->best.fitness.correct;
	dst->fan_copies     += 1;

	return size;
}

static void ee_evolver_retask(Evolver* evolver)
{
	const Task* task        = evolver->task;
	u32         output_bits = task->output_bits;

	ee_evolver_buffers(evolver);

	evolver->max_correct    = output_bits * task->rows;
	evolver->best.fitness   = ee_evolver_evaluate(evolver, &evolver->best);
	evolver->parent.fitness = ee_evolver_evaluate(evolver, &evolver->parent);

	if (ee_fitness_better(evolver->parent.fitness, evolver->best.fitness))
		ee_individual_copy(&evolver->best, &evolver->parent, evolver->node_count, output_bits);

	evolver->quiet_since = evolver->generation;

	if (evolver->best.fitness.correct != evolver->max_correct)
		evolver->solved_at = EE_NOT_SOLVED;
}

static Individual ee_evolver_finish(Evolver* evolver)
{
	for (u32 c = 0; c < EE_LAMBDA; c++)
	{
		ee_individual_free(&evolver->children[c]);
		ee_journal_free(&evolver->journal[c]);
		free(evolver->scratch[c]);
		free(evolver->fresh[c]);
		free(evolver->fresh_list[c]);
		free(evolver->child_users[c]);

		evolver->scratch[c]     = NULL;
		evolver->fresh[c]       = NULL;
		evolver->fresh_list[c]  = NULL;
		evolver->child_users[c] = NULL;
	}

	Individual result = evolver->best;

	if (!ee_fitness_better(evolver->best.fitness, evolver->parent.fitness))
	{
		result          = evolver->parent;
		evolver->parent = evolver->best;
	}

	ee_individual_free(&evolver->parent);

	free(evolver->values);
	free(evolver->columns);
	free(evolver->shapes);
	free(evolver->users);
	free(evolver->want);
	free(evolver->cone);
	free(evolver->stack);
	free(evolver->drop);
	free(evolver->places);
	free(evolver->place_old);
	free(evolver->shrink_refs);
	free(evolver->shrink_freed);
	free(evolver->shrink_kept);
	free(evolver->shrink_genes);
	free(evolver->shrink_edits);

	evolver->shrink_refs  = NULL;
	evolver->shrink_freed = NULL;
	evolver->shrink_kept  = NULL;
	evolver->shrink_genes = NULL;
	evolver->shrink_edits = NULL;
	evolver->values       = NULL;
	evolver->columns      = NULL;
	evolver->shapes       = NULL;
	evolver->users        = NULL;
	evolver->want         = NULL;
	evolver->care         = NULL;
	evolver->cone         = NULL;
	evolver->stack        = NULL;
	evolver->drop         = NULL;
	evolver->places       = NULL;
	evolver->place_old    = NULL;

	return result;
}

static Individual ee_evolve(const Task* task, const Library* library, u32 allowed, u32 node_count, u64 generations, u64 seed, const Netlist* start, bool verbose, u64* solved_at, EvolveHook hook, void* user)
{
	Evolver evolver;

	ee_evolver_init(&evolver, task, library, 0, allowed, node_count, seed, start, verbose);
	ee_evolver_run(&evolver, generations, hook, user);

	if (solved_at != NULL)
		*solved_at = evolver.solved_at;

	return ee_evolver_finish(&evolver);
}

static void ee_individual_netlist(Netlist* net, const Individual* individual, const Task* task, u32 node_count, const Library* library)
{
	ee_net_from_genome(net, &individual->genome, individual->active, task->input_count, task->input_widths, node_count, task->output_port_count, task->output_widths, library);
	ee_net_compact(net);
}

static u32 ee_net_score(const Netlist* net, const Library* library, const Task* task)
{
	const u64* in[EE_SAMPLE_MAX_BITS];
	u64*       out[EE_NET_MAX_OUTPUT_BITS];
	u64*       buffer = (u64*)malloc((size_t)task->output_bits * task->words * sizeof(u64));
	u32        errors = 0;

	assert(buffer != NULL);

	for (u32 k = 0; k < task->input_bits; k++)
		in[k] = task->inputs + (size_t)k * task->words;

	for (u32 j = 0; j < task->output_bits; j++)
		out[j] = buffer + (size_t)j * task->words;

	ee_net_eval(net, library, in, task->words, out);

	for (u32 j = 0; j < task->output_bits; j++)
	{
		for (u32 w = 0; w < task->words; w++)
		{
			u64 mask = w + 1 == task->words ? task->last_mask : ~0ull;

			errors += ee_popcount_u64((out[j][w] ^ task->targets[(size_t)j * task->words + w]) & mask);
		}
	}

	free(buffer);

	return task->output_bits * task->rows - errors;
}

static bool ee_net_correct(const Netlist* net, const Library* library, const Task* task)
{
	return ee_net_score(net, library, task) == task->output_bits * task->rows;
}

#endif // EE_EVOLVE_H
