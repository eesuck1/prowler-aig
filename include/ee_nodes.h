#ifndef EE_NODES_H
#define EE_NODES_H

#include "stdint.h"
#include "assert.h"
#include "stdlib.h"
#include "string.h"
#include "stdbool.h"

typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

typedef float    f32;
typedef double   f64;

#define EE_NODE_ARITY       (16)
#define EE_MAX_PORTS        (8)
#define EE_MAX_WIDTH        (16)
#define EE_REF_ZERO         (0xFFFF)

typedef struct Ref
{
	u16 id;
	u8  port;
	u8  offset;
	u8  inverted;
} Ref;

typedef struct Node
{
	u8  function_index;
	Ref inputs[EE_NODE_ARITY];
} Node;

typedef struct Genome
{
	Node* nodes;
	Ref*  outputs;
} Genome;

static Ref ee_ref(u32 id, u32 port, u32 offset)
{
	Ref ref;

	ref.id       = (u16)id;
	ref.port     = (u8)port;
	ref.offset   = (u8)offset;
	ref.inverted = 0;

	return ref;
}

static Ref ee_ref_flip(Ref ref, u32 flip)
{
	ref.inverted ^= (u8)(flip & 1);

	return ref;
}

static bool ee_ref_same(Ref a, Ref b)
{
	return a.id == b.id && a.port == b.port && a.offset == b.offset;
}

static bool ee_ref_equal(Ref a, Ref b)
{
	return ee_ref_same(a, b) && a.inverted == b.inverted;
}

static u64 ee_rand_u64(u64* state)
{
	u64 x;

	assert(state  != NULL);
	assert(*state != 0);

	x  = *state;
	x ^= x >> 12;
	x ^= x << 25;
	x ^= x >> 27;

	*state = x;

	return x * 0x2545F4914F6CDD1DULL;
}

static u32 ee_rand_below(u64* state, u32 bound)
{
	assert(bound > 0);

	return (u32)(ee_rand_u64(state) % bound);
}

static Genome ee_genome_new(u32 node_count, u32 output_bits)
{
	Genome genome = { 0 };

	assert(node_count  > 0);
	assert(output_bits > 0);

	genome.nodes   = (Node*)calloc(node_count, sizeof(Node));
	genome.outputs = (Ref*)calloc(output_bits, sizeof(Ref));

	assert(genome.nodes   != NULL);
	assert(genome.outputs != NULL);

	return genome;
}

static void ee_genome_free(Genome* genome)
{
	assert(genome != NULL);

	free(genome->nodes);
	free(genome->outputs);

	genome->nodes   = NULL;
	genome->outputs = NULL;
}

static Ref ee_random_ref(u32 address_limit, u64* rng)
{
	return ee_ref(ee_rand_below(rng, address_limit), ee_rand_below(rng, EE_MAX_PORTS), ee_rand_below(rng, EE_MAX_WIDTH));
}

static void ee_genome_randomize_node(Node* node, u32 address_limit, u32 first, u32 function_count, u64* rng)
{
	assert(first < function_count);

	node->function_index = (u8)(first + ee_rand_below(rng, function_count - first));

	for (u32 k = 0; k < EE_NODE_ARITY; k++)
		node->inputs[k] = ee_random_ref(address_limit, rng);
}

static void ee_genome_randomize(Genome* genome, u32 input_count, u32 node_count, u32 output_bits, u32 first, u32 function_count, u64* rng)
{
	assert(genome != NULL);
	assert(input_count > 0);
	assert(input_count + node_count < EE_REF_ZERO);
	assert(function_count > 0 && function_count <= UINT8_MAX + 1u);

	for (u32 i = 0; i < node_count; i++)
		ee_genome_randomize_node(&genome->nodes[i], input_count + i, first, function_count, rng);

	for (u32 j = 0; j < output_bits; j++)
		genome->outputs[j] = ee_random_ref(input_count + node_count, rng);
}

static void ee_genome_copy(Genome* dst, const Genome* src, u32 node_count, u32 output_bits)
{
	assert(dst != NULL && src != NULL);

	memcpy(dst->nodes, src->nodes, node_count * sizeof(Node));
	memcpy(dst->outputs, src->outputs, output_bits * sizeof(Ref));
}

#endif // EE_NODES_H
