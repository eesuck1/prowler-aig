#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define NOGDI
#define NOUSER

#include "windows.h"
#include "stdio.h"
#include "share.h"
#include "time.h"
#include "include/ee_nodes.h"
#include "include/ee_netlist.h"
#include "include/ee_library.h"
#include "include/ee_evolve.h"
#include "include/ee_mine.h"
#include "include/ee_dump.h"
#include "include/ee_store.h"
#include "include/ee_local.h"
#include "include/ee_rewrite.h"
#include "include/ee_resub.h"
#include "include/ee_cegis.h"
#include "include/ee_dashboard.h"
#include "include/ee_decompose.h"
#include "include/ee_profile.h"

#ifndef EE_ROUNDS
#define EE_ROUNDS           (12)
#endif
#define EE_RUNS             (32)
#ifndef EE_THREADS
#define EE_THREADS          (16)
#endif
#define EE_TRACE_EVERY      (10000)
#define EE_DASH_EVERY       (2000)
#define EE_NODES            (256)
#define EE_FLAT_NODES       (256)
#ifndef EE_GENERATIONS
#define EE_GENERATIONS      (400000)
#endif
#ifndef EE_FLAT_GENERATIONS
#define EE_FLAT_GENERATIONS (5000000)
#endif
#ifndef EE_BODY_GENERATIONS
#define EE_BODY_GENERATIONS (200000)
#endif
#ifndef EE_EPOCH
#define EE_EPOCH            (200000)
#endif
#ifndef EE_PATIENCE
#define EE_PATIENCE         (0)
#endif
#ifndef EE_PATIENCE_HONEST
#define EE_PATIENCE_HONEST  (1)
#endif
#ifndef EE_MIGRANTS
#define EE_MIGRANTS         (0)
#endif
#ifndef EE_MIGRANT_NOISE
#define EE_MIGRANT_NOISE    (0.05)
#endif
#ifndef EE_SAMPLE_FROM_BITS
#define EE_SAMPLE_FROM_BITS (0)
#endif
#ifndef EE_GATE_NO_MIGRATE
#define EE_GATE_NO_MIGRATE  (1)
#endif
#ifndef EE_MIGRATE_GUARD
#define EE_MIGRATE_GUARD    (3)
#endif
#ifndef EE_EXPLORERS
#define EE_EXPLORERS        (8)
#endif
#ifndef EE_EXPLORE_SOLVED
#define EE_EXPLORE_SOLVED   (1)
#endif
#ifndef EE_LOCAL_SAT
#define EE_LOCAL_SAT        (1)
#endif
#ifndef EE_LOCAL_SAT_WRONG
#define EE_LOCAL_SAT_WRONG  (256)
#endif
#define EE_WIRES            (1)
#ifndef EE_DROPOUT
#define EE_DROPOUT          (0.5)
#endif
#define EE_LOCAL_CACHE_PATH "assets/sat_cache.bin"
#ifndef EE_SAT_SECONDS
#define EE_SAT_SECONDS      (120)
#endif
#ifndef EE_SAT_PHASES
#define EE_SAT_PHASES       (1)
#endif
#ifndef EE_SAT_SHARE
#define EE_SAT_SHARE        (0.6)
#endif
#ifndef EE_SAT_MIN_SHARE
#define EE_SAT_MIN_SHARE    (30)
#endif
#ifndef EE_SAT_ACROSS
#define EE_SAT_ACROSS       (4)
#endif
#ifndef EE_SAT_REWRITE_FIRST
#define EE_SAT_REWRITE_FIRST (1)
#endif
#ifndef EE_ELITES
#define EE_ELITES           (2)
#endif
#ifndef EE_KEEP_BROKEN
#define EE_KEEP_BROKEN      (1)
#endif
#define EE_BLOCKS_ONLY      (0)
#ifndef EE_TEXTBOOK_RUNS
#define EE_TEXTBOOK_RUNS    (16)
#endif
#define EE_MINE_TOP         (4)
#define EE_SAVE_SOLUTION    (1)
#define EE_BODY_ATTEMPTS    (5)
#define EE_ADD_PER_ROUND    (3)
#ifndef EE_SALT
#define EE_SALT             (0)
#endif
#ifndef EE_MODULE_SKIP
#define EE_MODULE_SKIP      (1)
#endif

#ifndef EE_SKIP_SOLVED_FLAT
#define EE_SKIP_SOLVED_FLAT (1)
#endif

#ifndef EE_SEED_BEST_SHARE
#define EE_SEED_BEST_SHARE  (0.5)
#endif
#ifndef EE_FREE_COST_CAP
#define EE_FREE_COST_CAP    (2.0)
#endif
#ifndef EE_FREE_COST_EMPTY
#define EE_FREE_COST_EMPTY  (0.75)
#endif
#ifndef EE_DECOMPOSE_PATCH
#define EE_DECOMPOSE_PATCH  (1)
#endif
#ifndef EE_DECOMPOSE_SAT_SECONDS
#define EE_DECOMPOSE_SAT_SECONDS (60)
#endif
#ifndef EE_DECOMPOSE_CHAIN
#define EE_DECOMPOSE_CHAIN  (0)
#endif
#ifndef EE_DECOMPOSE_CHAIN_SECONDS
#define EE_DECOMPOSE_CHAIN_SECONDS (20)
#endif
#ifndef EE_DECOMPOSE_CHAIN_BUDGET
#define EE_DECOMPOSE_CHAIN_BUDGET (1000000)
#endif
#ifndef EE_DECOMPOSE_SHANNON
#define EE_DECOMPOSE_SHANNON (0)
#endif
#ifndef EE_DECOMPOSE_SPREAD
#define EE_DECOMPOSE_SPREAD (1)
#endif
#ifndef EE_DECOMPOSE_HALF
#define EE_DECOMPOSE_HALF   (1)
#endif
#ifndef EE_UNSOLVED_FANOUT
#define EE_UNSOLVED_FANOUT  (1)
#endif
#ifndef EE_UNSOLVED_STALL
#define EE_UNSOLVED_STALL   (100000)
#endif
#ifndef EE_UNSOLVED_CONE
#define EE_UNSOLVED_CONE    (8)
#endif
#ifndef EE_COMPRESS_CYCLES
#define EE_COMPRESS_CYCLES  (0)
#endif
#ifndef EE_OMEGA_START
#define EE_OMEGA_START      (EE_SAMPLE_START)
#endif
#ifndef EE_OMEGA_LIMIT
#define EE_OMEGA_LIMIT      (EE_SAMPLE_LIMIT)
#endif
#ifndef EE_FANOUT
#define EE_FANOUT           (1)
#endif
#ifndef EE_RESUB_AFTER
#define EE_RESUB_AFTER      (1)
#endif
#ifndef EE_FANOUT_SEEDED
#define EE_FANOUT_SEEDED    (1)
#endif
#ifndef EE_FANOUT_ROUNDS
#define EE_FANOUT_ROUNDS    (2)
#endif
#ifndef EE_FANOUT_LEADERS
#define EE_FANOUT_LEADERS   (3)
#endif
#ifndef EE_FANOUT_RHO
#define EE_FANOUT_RHO       (0.10)
#endif
#ifndef EE_FANOUT_GROWTH
#define EE_FANOUT_GROWTH    (0)
#endif
#define EE_FANOUT_GROW      (1.5)
#define EE_FANOUT_RHO_MAX   (0.30)
#ifndef EE_FANOUT_FLAT
#define EE_FANOUT_FLAT      (1)
#endif
#ifndef EE_FANOUT_CONE
#define EE_FANOUT_CONE      (8)
#endif
#ifndef EE_FANOUT_REPAIR
#define EE_FANOUT_REPAIR    (1)
#endif
#ifndef EE_FANOUT_REPAIR_SECONDS
#define EE_FANOUT_REPAIR_SECONDS (10)
#endif
#ifndef EE_FANOUT_EVENT
#define EE_FANOUT_EVENT     (1)
#endif
#ifndef EE_FANOUT_THIRDS
#define EE_FANOUT_THIRDS    (1)
#endif
#ifndef EE_FANOUT_PATIENCE
#define EE_FANOUT_PATIENCE  (4)
#endif
#ifndef EE_FANOUT_RECOVER
#define EE_FANOUT_RECOVER   (0.75)
#endif
#ifndef EE_FANOUT_STALL
#define EE_FANOUT_STALL     (4)
#endif
#ifndef EE_FANOUT_LOG
#define EE_FANOUT_LOG       "assets/fanout_log3.csv"
#endif
#define EE_FANOUT_HORIZON   (4)
#define EE_FANOUT_OPEN      (16)
#define EE_FANOUT_MAX_LEADERS (EE_FANOUT_LEADERS > 3 ? EE_FANOUT_LEADERS : 3)

typedef struct Problem
{
	const char*    name;
	Task           task;
	const char**   input_names;
	const char**   output_names;
	u32            minimum;
	const Netlist* reference;
	bool           sampled;
} Problem;

static const char* adder_inputs[]  = { "a", "b", "cin" };
static const char* adder_outputs[] = { "s", "cout" };
static const char* body_inputs[]   = { "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15" };
static const char* body_outputs[]  = { "y0", "y1", "y2", "y3", "y4", "y5", "y6", "y7" };

static u64 ee_truth_add(u32 row, u32 bits)
{
	u32 mask = (1u << bits) - 1;
	u32 a    = row & mask;
	u32 b    = (row >> bits) & mask;
	u32 cin  = (row >> (2 * bits)) & 1;

	return a + b + cin;
}

static u64 ee_truth_add1(u32 row)
{
	return ee_truth_add(row, 1);
}

static u64 ee_truth_add2(u32 row)
{
	return ee_truth_add(row, 2);
}

static u64 ee_truth_add4(u32 row)
{
	return ee_truth_add(row, 4);
}

static u64 ee_truth_add3(u32 row)
{
	return ee_truth_add(row, 3);
}

static Problem ee_adder_problem(const char* name, u32 bits, u64 (*truth)(u32 row))
{
	u8      inputs[3]  = { (u8)bits, (u8)bits, 1 };
	u8      outputs[2] = { (u8)bits, 1 };
	Problem problem    = { name, ee_task_new(3, inputs, 2, outputs, truth), adder_inputs, adder_outputs };

	return problem;
}

static const char* subtractor_inputs[]  = { "a", "b", "bin" };
static const char* subtractor_outputs[] = { "d", "bout" };

static u64 ee_truth_sub(u32 row, u32 bits)
{
	u32 mask = (1u << bits) - 1;
	s32 a    = (s32)(row & mask);
	s32 b    = (s32)((row >> bits) & mask);
	s32 bin  = (s32)((row >> (2 * bits)) & 1);
	s32 d    = a - b - bin;

	return (u64)((u32)d & mask) | ((u64)(d < 0) << bits);
}

static u64 ee_truth_sub1(u32 row)
{
	return ee_truth_sub(row, 1);
}

static u64 ee_truth_sub2(u32 row)
{
	return ee_truth_sub(row, 2);
}

static u64 ee_truth_sub3(u32 row)
{
	return ee_truth_sub(row, 3);
}

static u64 ee_truth_sub4(u32 row)
{
	return ee_truth_sub(row, 4);
}

static Problem ee_subtractor_problem(const char* name, u32 bits, u64 (*truth)(u32 row))
{
	Problem problem = ee_adder_problem(name, bits, truth);

	problem.input_names  = subtractor_inputs;
	problem.output_names = subtractor_outputs;

	return problem;
}

static const char* multiplier_inputs[]  = { "a", "b" };
static const char* multiplier_outputs[] = { "p" };

static u64 ee_truth_mul(u32 row, u32 bits)
{
	u32 mask = (1u << bits) - 1;
	u32 a    = row & mask;
	u32 b    = (row >> bits) & mask;

	return (u64)a * b;
}

static u64 ee_truth_mul2(u32 row)
{
	return ee_truth_mul(row, 2);
}

static u64 ee_truth_mul3(u32 row)
{
	return ee_truth_mul(row, 3);
}

static u64 ee_truth_mul4(u32 row)
{
	return ee_truth_mul(row, 4);
}

static const char* divider_outputs[] = { "q", "r" };

static u64 ee_truth_div(u32 row, u32 bits)
{
	u32 mask = (1u << bits) - 1;
	u32 a    = row & mask;
	u32 b    = (row >> bits) & mask;
	u32 q    = b == 0 ? mask : a / b;
	u32 r    = b == 0 ? a : a % b;

	return q | ((u64)r << bits);
}

static u64 ee_truth_div2(u32 row)
{
	return ee_truth_div(row, 2);
}

static u64 ee_truth_div3(u32 row)
{
	return ee_truth_div(row, 3);
}

static Problem ee_divider_problem(const char* name, u32 bits, u64 (*truth)(u32 row))
{
	u8      inputs[2]  = { (u8)bits, (u8)bits };
	u8      outputs[2] = { (u8)bits, (u8)bits };
	Problem problem    = { name, ee_task_new(2, inputs, 2, outputs, truth), multiplier_inputs, divider_outputs };

	return problem;
}

static Problem ee_multiplier_problem(const char* name, u32 bits, u64 (*truth)(u32 row))
{
	u8      inputs[2]  = { (u8)bits, (u8)bits };
	u8      outputs[1] = { (u8)(2 * bits) };
	Problem problem    = { name, ee_task_new(2, inputs, 1, outputs, truth), multiplier_inputs, multiplier_outputs };

	return problem;
}

static const char* count_inputs[]  = { "x" };
static const char* count_outputs[] = { "c" };

static const char* square_outputs[] = { "y" };

static u64 ee_truth_sqr4(u32 row)
{
	return (u64)(row & 15u) * (row & 15u);
}

static Problem ee_square_problem(const char* name, u32 bits, u64 (*truth)(u32 row))
{
	u8      inputs[1]  = { (u8)bits };
	u8      outputs[1] = { (u8)(2 * bits) };
	Problem problem    = { name, ee_task_new(1, inputs, 1, outputs, truth), count_inputs, square_outputs };

	return problem;
}

static u64 ee_truth_isqrt8(u32 row)
{
	u64 root = 0;

	while ((root + 1) * (root + 1) <= (row & 255u))
		root++;

	return root;
}

static Problem ee_root_problem(const char* name, u32 bits, u64 (*truth)(u32 row))
{
	u8      inputs[1]  = { (u8)bits };
	u8      outputs[1] = { (u8)(bits / 2) };
	Problem problem    = { name, ee_task_new(1, inputs, 1, outputs, truth), count_inputs, square_outputs };

	return problem;
}

static u64 ee_truth_popcount(u32 row)
{
	return (u64)ee_popcount_u64(row);
}

static Problem ee_count_problem(const char* name, u32 bits)
{
	u8      inputs[1]  = { (u8)bits };
	u8      outputs[1] = { (u8)(bits == 2 ? 2 : bits == 4 ? 3 : 4) };
	Problem problem    = { name, ee_task_new(1, inputs, 1, outputs, ee_truth_popcount), count_inputs, count_outputs };

	return problem;
}

static const char* select_inputs[]  = { "d", "s" };
static const char* shifter_inputs[] = { "x", "s" };
static const char* select_outputs[] = { "y" };

static u64 ee_truth_mux2(u32 row)
{
	return ((row & 3u) >> (row >> 2)) & 1u;
}

static u64 ee_truth_mux4(u32 row)
{
	return ((row & 15u) >> (row >> 4)) & 1u;
}

static u64 ee_truth_shl4(u32 row)
{
	return ((row & 15u) << (row >> 4)) & 15u;
}

static u64 ee_truth_shr4(u32 row)
{
	return (row & 15u) >> (row >> 4);
}

static u64 ee_truth_rol4(u32 row)
{
	u32 x = row & 15u;
	u32 s = row >> 4;

	return ((x << s) | (x >> (4 - s))) & 15u;
}

static u64 ee_truth_ror4(u32 row)
{
	u32 x = row & 15u;
	u32 s = row >> 4;

	return ((x >> s) | (x << (4 - s))) & 15u;
}

static Problem ee_select_problem(const char* name, u32 data_bits, u32 select_bits, u32 output_bits, const char** input_names, u64 (*truth)(u32 row))
{
	u8      inputs[2]  = { (u8)data_bits, (u8)select_bits };
	u8      outputs[1] = { (u8)output_bits };
	Problem problem    = { name, ee_task_new(2, inputs, 1, outputs, truth), input_names, select_outputs };

	return problem;
}

static const char* compare_inputs[]  = { "a", "b", "igt", "ilt", "ieq" };
static const char* compare_outputs[] = { "gt", "lt", "eq" };

static u64 ee_truth_7485(u32 row)
{
	u32 a   = row & 15u;
	u32 b   = (row >> 4) & 15u;
	u32 igt = (row >> 8) & 1u;
	u32 ilt = (row >> 9) & 1u;
	u32 ieq = (row >> 10) & 1u;

	if (a > b)
		return 1u;

	if (a < b)
		return 2u;

	if (ieq)
		return 4u;

	return (u64)(!ilt) | (u64)(!igt) << 1;
}

static const char* magnitude_inputs[] = { "a", "b" };

static u64 ee_truth_magnitude(u32 row, u32 bits)
{
	u32 mask = (1u << bits) - 1u;
	u32 a    = row & mask;
	u32 b    = (row >> bits) & mask;

	return a > b ? 1u : a < b ? 2u : 4u;
}

static u64 ee_truth_cmp2(u32 row)
{
	return ee_truth_magnitude(row, 2);
}

static u64 ee_truth_cmp3(u32 row)
{
	return ee_truth_magnitude(row, 3);
}

static u64 ee_truth_cmp4(u32 row)
{
	return ee_truth_magnitude(row, 4);
}

static Problem ee_magnitude_problem(const char* name, u32 bits, u64 (*truth)(u32 row))
{
	u8      inputs[2]  = { (u8)bits, (u8)bits };
	u8      outputs[3] = { 1, 1, 1 };
	Problem problem    = { name, ee_task_new(2, inputs, 3, outputs, truth), magnitude_inputs, compare_outputs };

	return problem;
}

static Problem ee_compare_problem(const char* name, u64 (*truth)(u32 row))
{
	u8      inputs[5]  = { 4, 4, 1, 1, 1 };
	u8      outputs[3] = { 1, 1, 1 };
	Problem problem    = { name, ee_task_new(5, inputs, 3, outputs, truth), compare_inputs, compare_outputs };

	return problem;
}

static const char* alu_inputs[]  = { "a", "b", "s", "m", "cn" };
static const char* alu_outputs[] = { "f", "cn4", "x", "y", "aeqb" };

static u64 ee_truth_74181(u32 row)
{
	u32 a  = row & 15u;
	u32 b  = (row >> 4) & 15u;
	u32 s  = (row >> 8) & 15u;
	u32 m  = (row >> 12) & 1u;
	u32 cn = (row >> 13) & 1u;
	u32 nm = m ^ 1u;
	u32 e[4];
	u32 d[4];
	u32 c[4];

	for (u32 i = 0; i < 4; i++)
	{
		u32 ai = (a >> i) & 1u;
		u32 bi = (b >> i) & 1u;

		e[i] = 1u ^ ((ai & bi & (s >> 3)) | (ai & (bi ^ 1u) & (s >> 2) & 1u));
		d[i] = 1u ^ (ai | (bi & s & 1u) | ((bi ^ 1u) & (s >> 1) & 1u));
	}

	c[0] = 1u ^ (cn & nm);
	c[1] = 1u ^ ((nm & d[0]) | (nm & e[0] & cn));
	c[2] = 1u ^ ((nm & d[1]) | (nm & e[1] & d[0]) | (nm & e[1] & e[0] & cn));
	c[3] = 1u ^ ((nm & d[2]) | (nm & e[2] & d[1]) | (nm & e[2] & e[1] & d[0]) | (nm & e[2] & e[1] & e[0] & cn));

	u32 f = 0;

	for (u32 i = 0; i < 4; i++)
		f |= (e[i] ^ d[i] ^ c[i]) << i;

	u32 all  = e[0] & e[1] & e[2] & e[3];
	u32 y    = 1u ^ (d[3] | (e[3] & d[2]) | (e[3] & e[2] & d[1]) | (e[3] & e[2] & e[1] & d[0]));
	u32 x    = 1u ^ all;
	u32 cn4  = (y ^ 1u) | (all & cn);
	u32 aeqb = (f == 15u);

	return (u64)(f | cn4 << 4 | x << 5 | y << 6 | aeqb << 7);
}

static Problem ee_alu_problem(const char* name, u64 (*truth)(u32 row))
{
	u8      inputs[5]  = { 4, 4, 4, 1, 1 };
	u8      outputs[5] = { 4, 1, 1, 1, 1 };
	Problem problem    = { name, ee_task_new(5, inputs, 5, outputs, truth), alu_inputs, alu_outputs };

	return problem;
}

static Ref ee_aig_or(Netlist* net, Ref a, Ref b)
{
	return ee_ref_flip(ee_gate_and(net, ee_ref_flip(a, 1), ee_ref_flip(b, 1)), 1);
}

static Ref ee_aig_xor(Netlist* net, Ref a, Ref b)
{
	return ee_aig_or(net, ee_gate_and(net, a, ee_ref_flip(b, 1)), ee_gate_and(net, ee_ref_flip(a, 1), b));
}

static Ref ee_aig_and3(Netlist* net, Ref a, Ref b, Ref c)
{
	return ee_gate_and(net, ee_gate_and(net, a, b), c);
}

static void ee_alu_reference(Netlist* net)
{
	u8  inputs[5]  = { 4, 4, 4, 1, 1 };
	u8  outputs[5] = { 4, 1, 1, 1, 1 };
	Ref m          = ee_ref(3, 0, 0);
	Ref cn         = ee_ref(4, 0, 0);
	Ref nm         = ee_ref_flip(m, 1);
	Ref e[4];
	Ref d[4];
	Ref c[4];
	Ref f[4];

	ee_net_init(net, 5, inputs, 5, outputs);

	for (u32 i = 0; i < 4; i++)
	{
		Ref a  = ee_ref(0, 0, i);
		Ref b  = ee_ref(1, 0, i);
		Ref nb = ee_ref_flip(b, 1);

		e[i] = ee_ref_flip(ee_aig_or(net, ee_aig_and3(net, a, b, ee_ref(2, 0, 3)), ee_aig_and3(net, a, nb, ee_ref(2, 0, 2))), 1);
		d[i] = ee_ref_flip(ee_aig_or(net, a, ee_aig_or(net, ee_gate_and(net, b, ee_ref(2, 0, 0)), ee_gate_and(net, nb, ee_ref(2, 0, 1)))), 1);
	}

	Ref e10  = ee_gate_and(net, e[1], e[0]);
	Ref e21  = ee_gate_and(net, e[2], e[1]);
	Ref e210 = ee_gate_and(net, e[2], e10);
	Ref e32  = ee_gate_and(net, e[3], e[2]);
	Ref e321 = ee_gate_and(net, e[3], e21);
	Ref all  = ee_gate_and(net, e[3], e210);

	c[0] = ee_ref_flip(ee_gate_and(net, cn, nm), 1);
	c[1] = ee_ref_flip(ee_aig_or(net, ee_gate_and(net, nm, d[0]), ee_aig_and3(net, nm, e[0], cn)), 1);
	c[2] = ee_ref_flip(ee_aig_or(net, ee_aig_or(net, ee_gate_and(net, nm, d[1]), ee_aig_and3(net, nm, e[1], d[0])), ee_aig_and3(net, nm, e10, cn)), 1);
	c[3] = ee_ref_flip(ee_aig_or(net, ee_aig_or(net, ee_gate_and(net, nm, d[2]), ee_aig_and3(net, nm, e[2], d[1])), ee_aig_or(net, ee_aig_and3(net, nm, e21, d[0]), ee_aig_and3(net, nm, e210, cn))), 1);

	for (u32 i = 0; i < 4; i++)
	{
		f[i]            = ee_aig_xor(net, ee_aig_xor(net, e[i], d[i]), c[i]);
		net->outputs[i] = f[i];
	}

	Ref y = ee_ref_flip(ee_aig_or(net, ee_aig_or(net, d[3], ee_gate_and(net, e[3], d[2])), ee_aig_or(net, ee_gate_and(net, e32, d[1]), ee_gate_and(net, e321, d[0]))), 1);

	net->outputs[4] = ee_aig_or(net, ee_ref_flip(y, 1), ee_gate_and(net, all, cn));
	net->outputs[5] = ee_ref_flip(all, 1);
	net->outputs[6] = y;
	net->outputs[7] = ee_gate_and(net, ee_gate_and(net, f[0], f[1]), ee_gate_and(net, f[2], f[3]));

	ee_net_compact(net);
}

static u32 ee_salt = EE_SALT;

static u32 ee_patch_reach(u32 total)
{
	return total / 8 > EE_LOCAL_SAT_WRONG ? total / 8 : EE_LOCAL_SAT_WRONG;
}

static u64 ee_seed(u32 round, u32 run, u64 salt)
{
	u64 seed = 0x9E3779B97F4A7C15ULL * (round * 1000ull + run + 1) ^ salt ^ (0xD1B54A32D192ED03ULL * (u64)ee_salt);

	return seed != 0 ? seed : 1;
}

static void ee_dump_library(const Library* library)
{
	char path[96];

	for (u32 i = 1; i < library->count; i++)
	{
		const Module* module = &library->modules[i];

		snprintf(path, sizeof(path), "assets/module_%s.bin", module->name);
		ee_net_dump(path, &module->body, body_inputs, body_outputs, library);
	}
}

typedef void (*Job)(void* context, u32 index);

typedef struct Pool
{
	Job           job;
	void*         context;
	u32           count;
	volatile LONG next;
} Pool;

static DWORD WINAPI ee_pool_worker(LPVOID parameter)
{
	Pool* pool = (Pool*)parameter;

	for (;;)
	{
		LONG index = InterlockedIncrement(&pool->next) - 1;

		if (index >= (LONG)pool->count)
			return 0;

		pool->job(pool->context, (u32)index);
	}
}

static void ee_parallel(u32 count, Job job, void* context)
{
	HANDLE threads[EE_THREADS];
	Pool   pool    = { job, context, count, 0 };
	u32    workers = count < EE_THREADS ? count : EE_THREADS;

	for (u32 t = 0; t < workers; t++)
	{
		threads[t] = CreateThread(NULL, 4u << 20, ee_pool_worker, &pool, 0, NULL);

		assert(threads[t] != NULL);
	}

	WaitForMultipleObjects(workers, threads, TRUE, INFINITE);

	for (u32 t = 0; t < workers; t++)
		CloseHandle(threads[t]);
}

typedef struct Trace
{
	const Problem* problem;
	const Library* library;
	u32            round;
	u32            run;
	char           stage;
	u32            frame;
} Trace;

static FILE* ee_trace_index;

static void ee_trace_hook(void* user, u64 generation, const Individual* parent, u32 node_count, bool improved)
{
	Trace*      trace = (Trace*)user;
	const Task* task  = &trace->problem->task;
	u32         total = task->output_bits * task->rows;
	bool        tick  = generation % EE_TRACE_EVERY == 0;

	if (improved || generation % EE_DASH_EVERY == 0)
		ee_dash_point(trace->run, generation, parent->fitness.correct, total, parent->fitness.cost, improved || tick);

	bool live     = improved && ee_dash_live_better(parent->fitness.correct, parent->fitness.cost);
	bool families = improved && ee_dash_counting();

	if (live || families)
	{
		Netlist* net = (Netlist*)malloc(sizeof(Netlist));

		assert(net != NULL);

		ee_individual_netlist(net, parent, task, node_count, trace->library);

		if (families)
			ee_dash_families(trace->run, net, trace->library);

		if (live)
			ee_dash_live_set(trace->run, net, parent->fitness.correct, total, parent->fitness.cost);

		free(net);
	}

	if (ee_trace_index == NULL || (!improved && !tick))
		return;

	if (improved)
	{
		Netlist* net = (Netlist*)malloc(sizeof(Netlist));
		char     name[64];
		char     path[96];

		assert(net != NULL);

		ee_individual_netlist(net, parent, task, node_count, trace->library);

		snprintf(name, sizeof(name), "%s_r%u_%c_run%u_%05u.bin", trace->problem->name, trace->round, trace->stage, trace->run, trace->frame++);
		snprintf(path, sizeof(path), "assets/trace/%s", name);

		ee_net_dump(path, net, trace->problem->input_names, trace->problem->output_names, trace->library);

		fprintf(ee_trace_index, "F %s %llu %u %u %u %u\n", name, (unsigned long long)generation, parent->fitness.correct, total, parent->fitness.cost, parent->fitness.active_count);
		free(net);
	}

	if (tick)
		fprintf(ee_trace_index, "P %s_r%u_%c %u %llu %u %u %u %u\n", trace->problem->name, trace->round, trace->stage, trace->run, (unsigned long long)generation, parent->fitness.correct, total, parent->fitness.cost, parent->fitness.active_count);

	fflush(ee_trace_index);
}

#define EE_HOOK_EPOCH (0)
#define EE_HOOK_LAST  (1)
#define EE_HOOK_END   (2)

struct StageRuns;

typedef bool (*EpochHook)(struct StageRuns* stage, const char* name, u64 done, u32 when);

typedef struct StageRuns
{
	Evolver   evolvers[EE_RUNS];
	Trace     traces[EE_RUNS];
	bool      enabled[EE_RUNS];
	u32       lineage[EE_RUNS];
	bool      proven[EE_RUNS];
	u32       guard[EE_RUNS];
	u64       generations;
	bool      stop_solved;
	u32       migrations;
	u32       fanouts;
	u32       leader_turn;
	u32       improved;
	EpochHook epoch_hook;
} StageRuns;

static u32 ee_fan_family[EE_RUNS];
static u32 ee_fan_guard[EE_RUNS];
static u32 ee_round_migrations;

static void ee_epoch_job(void* context, u32 run)
{
	StageRuns* stage = (StageRuns*)context;
	Evolver*   ev    = &stage->evolvers[run];

	if (!stage->enabled[run])
		return;

	u64 left = stage->generations - ev->generation;

	ee_evolver_run(ev, left < EE_EPOCH ? left : EE_EPOCH, ee_trace_hook, &stage->traces[run]);
}

static void ee_migrate(StageRuns* stage)
{
	u32 order[EE_RUNS];
	u32 count = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
		if (stage->enabled[run])
			order[count++] = run;

	for (u32 i = 1; i < count; i++)
	{
		u32 item = order[i];
		u32 j    = i;

		while (j > 0 && ee_fitness_better(stage->evolvers[item].best.fitness, stage->evolvers[order[j - 1]].best.fitness))
		{
			order[j] = order[j - 1];
			j--;
		}

		order[j] = item;
	}

	u32 migrants = EE_MIGRANTS < count / 2 ? EE_MIGRANTS : count / 2;
	u32 moved    = 0;

	for (u32 k = 0; k < migrants; k++)
	{
		u32      donor  = order[k];
		u32      target = order[count - 1 - k];
		Evolver* from   = &stage->evolvers[donor];
		Evolver* to     = &stage->evolvers[target];

		if (to->best.fitness.correct == to->max_correct)
			continue;

		if (EE_MIGRATE_GUARD > 0 && stage->guard[target] > 0)
		{
			printf("migration: run %u protected for %u more epochs, skipped\n", target, stage->guard[target]);
			continue;
		}

		if (!ee_fitness_better(from->best.fitness, to->best.fitness))
			continue;

		printf("migration at %llu: run %u (%u correct, %u " EE_COST_UNIT ") <- run %u (%u correct, %u " EE_COST_UNIT ")\n", (unsigned long long)to->generation, target, to->best.fitness.correct, to->best.fitness.cost, donor, from->best.fitness.correct, from->best.fitness.cost);

		ee_evolver_adopt(to, from, EE_MIGRANT_NOISE);

		stage->lineage[target] = stage->lineage[donor];
		stage->migrations     += 1;
		ee_round_migrations   += 1;
		moved++;

		ee_trace_hook(&stage->traces[target], to->generation, &to->best, to->node_count, true);
	}

	u64 generation = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
		if (stage->enabled[run] && stage->evolvers[run].generation > generation)
			generation = stage->evolvers[run].generation;

	ee_dash_migration(generation, stage->lineage, EE_RUNS);

	if (moved > 0)
		ee_dash_event("migration at %llu: %u runs replaced by copies of the best", (unsigned long long)generation, moved);
}

static void ee_pick_explorers(StageRuns* stage, u32 explorers, bool solved_only, u64* rng)
{
	u32 order[EE_RUNS];
	u32 picked = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
		order[run] = run;

	for (u32 i = EE_RUNS; i-- > 1;)
	{
		u32 j    = ee_rand_below(rng, i + 1);
		u32 swap = order[i];

		order[i] = order[j];
		order[j] = swap;
	}

	for (u32 i = 0; i < EE_RUNS; i++)
	{
		Evolver* ev       = &stage->evolvers[order[i]];
		bool     eligible = stage->enabled[order[i]] && (!solved_only || ev->best.fitness.correct == ev->max_correct);
		bool     explore  = eligible && picked < explorers;

		picked += explore;

		ee_evolver_explore(ev, explore);
	}
}

static Sample     ee_sample;
static ProofCache ee_proofs;
static Netlist    ee_alu_net;

static bool ee_sampling(const Problem* problem)
{
	return ee_sample.task == &problem->task;
}

static bool ee_flatten(Netlist* flat, const Netlist* net, const Library* library)
{
	if (!ee_net_flat(net))
		return ee_net_inline(flat, net, library, -1);

	*flat = *net;

	return true;
}

static s32 ee_prove(const Problem* problem, const Library* library, const Netlist* net)
{
	Netlist* flat   = (Netlist*)malloc(sizeof(Netlist));
	u64      row    = 0;
	s32      status = EE_MITER_UNKNOWN;

	assert(flat != NULL);
	assert(ee_sampling(problem));

	if (ee_flatten(flat, net, library))
	{
		u64 key = ee_net_key(flat);

		status = ee_proof_find(&ee_proofs, key, &row);

		if (status == EE_MITER_MISSING)
		{
			status = ee_miter(flat, problem->reference, library, EE_MITER_BUDGET, &row);

			ee_proof_store(&ee_proofs, key, status, row);
		}
	}

	if (status == EE_MITER_DIFFER)
		ee_sample_note(&ee_sample, row);

	free(flat);

	return status;
}

static bool ee_verified(const Problem* problem, const Library* library, const Netlist* net)
{
	return !ee_sampling(problem) || ee_prove(problem, library, net) == EE_MITER_EQUAL;
}

static bool ee_solution(const Problem* problem, const Library* library, const Netlist* net)
{
	return ee_net_correct(net, library, &problem->task) && ee_verified(problem, library, net);
}

static u32 ee_sample_update(const char* name)
{
	u32 rows  = ee_sample.count;
	u32 found = ee_sample_commit(&ee_sample);

	if (found > 0)
	{
		printf("%s: %u counterexamples, sample %u -> %u rows\n", name, found, rows, ee_sample.count);
		ee_dash_event("%s: %u counterexamples, sample %u -> %u rows", name, found, rows, ee_sample.count);
	}

	return found;
}

typedef struct ProofJob
{
	const Problem* problem;
	const Library* library;
	Netlist*       nets;
	u32            runs[EE_RUNS];
	s32            status[EE_RUNS];
	u64            rows[EE_RUNS];
} ProofJob;

static void ee_proof_job(void* context, u32 index)
{
	ProofJob* job = (ProofJob*)context;
	u32       run = job->runs[index];

	job->status[run] = ee_miter(&job->nets[run], job->problem->reference, job->library, EE_MITER_BUDGET, &job->rows[run]);
}

static u32 ee_cegis_epoch(StageRuns* stage, const char* name)
{
	const Problem* problem = stage->traces[0].problem;
	const Library* library = stage->traces[0].library;

	for (u32 run = 0; run < EE_RUNS; run++)
		stage->proven[run] = stage->enabled[run] && stage->evolvers[run].best.fitness.correct == stage->evolvers[run].max_correct;

	if (!ee_sampling(problem))
		return 0;

	static ProofJob job;

	Netlist* net     = (Netlist*)malloc(sizeof(Netlist));
	u64      keys[EE_RUNS];
	bool     flat[EE_RUNS];
	u32      count   = 0;
	u32      correct = 0;
	u32      unknown = 0;
	u32      proven  = 0;

	job.problem = problem;
	job.library = library;
	job.nets    = (Netlist*)malloc(EE_RUNS * sizeof(Netlist));

	assert(net != NULL && job.nets != NULL);

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		const Evolver* ev  = &stage->evolvers[run];
		u64            row = 0;

		job.status[run] = EE_MITER_MISSING;
		flat[run]       = false;

		if (!stage->proven[run])
			continue;

		correct += 1;

		ee_individual_netlist(net, &ev->best, ev->task, ev->node_count, library);

		flat[run] = ee_flatten(&job.nets[run], net, library);

		if (!flat[run])
			continue;

		keys[run]       = ee_net_key(&job.nets[run]);
		job.status[run] = ee_proof_find(&ee_proofs, keys[run], &row);
		job.rows[run]   = row;

		if (job.status[run] == EE_MITER_MISSING)
			job.runs[count++] = run;
	}

	if (count > 0)
		ee_parallel(count, ee_proof_job, &job);

	for (u32 i = 0; i < count; i++)
		ee_proof_store(&ee_proofs, keys[job.runs[i]], job.status[job.runs[i]], job.rows[job.runs[i]]);

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		if (!stage->proven[run])
			continue;

		s32 status = flat[run] ? job.status[run] : EE_MITER_UNKNOWN;

		stage->proven[run] = status == EE_MITER_EQUAL;
		proven            += status == EE_MITER_EQUAL;
		unknown           += status == EE_MITER_UNKNOWN;

		if (status == EE_MITER_DIFFER)
			ee_sample_note(&ee_sample, job.rows[run]);

		if (status == EE_MITER_DIFFER && job.problem->reference == NULL && ee_table_ready)
		{
			u64 extra[EE_TABLE_BATCH];
			u32 more = ee_table_wrong(&job.nets[run], job.library, extra, EE_TABLE_BATCH);

			for (u32 i = 0; i < more; i++)
				ee_sample_push(&ee_sample, extra[i], EE_SAMPLE_PINNED);
		}
	}

	u32 rows  = ee_sample.count;
	u32 found = ee_sample_commit(&ee_sample);

	for (u32 run = 0; run < EE_RUNS && found > 0; run++)
		if (stage->enabled[run])
			ee_evolver_retask(&stage->evolvers[run]);

	s32 best = -1;

	for (u32 run = 0; run < EE_RUNS; run++)
		if (stage->enabled[run] && (best < 0 || ee_fitness_better(stage->evolvers[run].best.fitness, stage->evolvers[best].best.fitness)))
			best = (s32)run;

	f64 holdout = 0.0;

	if (best >= 0)
	{
		const Evolver* ev = &stage->evolvers[best];

		ee_individual_netlist(net, &ev->best, ev->task, ev->node_count, library);

		holdout = ee_sample_holdout(&ee_sample, net, (ee_sample.start + 63) / 64 * 64);
	}

	printf("%s: sample %u -> %u rows, %u counterexamples, %u of %u correct on sample verified, %u unknown, hold-out error %.4f%%\n", name, rows, ee_sample.count, found, proven, correct, unknown, 100.0 * holdout);
	ee_dash_event("%s: sample %u rows, %u counterexamples, %u of %u verified, hold-out %.3f%%", name, ee_sample.count, found, proven, correct, 100.0 * holdout);

	free(job.nets);
	free(net);

	return found;
}

static void ee_unsolved_fanout(StageRuns* stage, const char* name)
{
	s32 leaders[EE_FANOUT_LEADERS];
	u32 count = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
		if (stage->enabled[run] && stage->evolvers[run].best.fitness.correct == stage->evolvers[run].max_correct)
			return;

	for (u32 l = 0; l < EE_FANOUT_LEADERS; l++)
	{
		s32 pick = -1;

		for (u32 run = 0; run < EE_RUNS; run++)
		{
			bool seen = false;

			for (u32 k = 0; k < count && !seen; k++)
				seen = leaders[k] == (s32)run;

			if (!stage->enabled[run] || !stage->evolvers[run].gates || seen)
				continue;

			if (pick < 0 || ee_fitness_better(stage->evolvers[run].best.fitness, stage->evolvers[pick].best.fitness))
				pick = (s32)run;
		}

		if (pick < 0)
			break;

		leaders[count++] = pick;
	}

	if (count == 0)
		return;

	u32 copies = 0;
	u32 cones  = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		Evolver* ev     = &stage->evolvers[run];
		bool     leader = false;

		for (u32 k = 0; k < count && !leader; k++)
			leader = leaders[k] == (s32)run;

		if (!stage->enabled[run] || !ev->gates || leader || ev->generation - ev->fan_since < EE_UNSOLVED_STALL)
			continue;

		u32      from = (u32)leaders[stage->leader_turn++ % count];
		Evolver* src  = &stage->evolvers[from];

		assert(src->task == ev->task && src->node_count == ev->node_count);

		cones += ee_evolver_fanout(ev, src, EE_UNSOLVED_CONE);

		stage->lineage[run] = stage->lineage[from];
		stage->guard[run]   = EE_MIGRATE_GUARD;
		copies             += 1;

		ee_trace_hook(&stage->traces[run], ev->generation, &ev->best, ev->node_count, true);
	}

	stage->fanouts += copies;

	if (copies > 0)
	{
		printf("%s: unsolved fan-out, %u stalled runs replaced by copies of %u leaders (%u correct), mean cone %.1f gates\n", name, copies, count, stage->evolvers[leaders[0]].best.fitness.correct, (f64)cones / copies);
		ee_dash_event("%s: unsolved fan-out of %u runs", name, copies);
	}
}

static bool ee_stage_progress(Fitness now, Fitness last, u32 max_correct)
{
	if (now.correct != last.correct)
		return now.correct > last.correct;

	bool open = now.correct < max_correct;

	if (EE_PATIENCE_HONEST && open)
		return false;

	return now.cost < last.cost;
}

static u32 ee_run_stage(StageRuns* stage, const char* name, u32 explorers, bool solved_only)
{
	Fitness start[EE_RUNS];

	for (u32 run = 0; run < EE_RUNS; run++)
		start[run] = stage->evolvers[run].best.fitness;

	if (EE_KICK_C <= 0.0)
		explorers = 0;

	u32     floor = stage->traces[0].problem->minimum;
	u64     rng   = 0x9E3779B97F4A7C15ull ^ stage->generations ^ (u64)ee_salt;
	u32     stale = 0;
	Fitness last[EE_RUNS];

	memcpy(last, start, sizeof(last));

	if (ee_cegis_epoch(stage, name) > 0)
		for (u32 run = 0; run < EE_RUNS; run++)
			last[run] = stage->evolvers[run].best.fitness;

	for (u64 done = 0; done < stage->generations; done += EE_EPOCH)
	{
		bool reached = false;
		bool solved  = false;

		for (u32 run = 0; run < EE_RUNS && floor > 0; run++)
			reached = reached || (stage->enabled[run] && stage->proven[run] && stage->evolvers[run].best.fitness.cost <= floor);

		for (u32 run = 0; run < EE_RUNS && stage->stop_solved; run++)
			solved = solved || (stage->enabled[run] && stage->proven[run]);

		if (reached || solved || ee_dash_skipping())
		{
			const char* reason = reached ? "known minimum reached" : solved ? "first solution found" : "skipped";

			printf("%s: stopped at %llu, %s\n", name, (unsigned long long)done, reason);
			ee_dash_event("%s stopped at %llu: %s", name, (unsigned long long)done, reason);
			break;
		}

		ee_pick_explorers(stage, explorers, solved_only, &rng);
		ee_parallel(EE_RUNS, ee_epoch_job, stage);

		bool progress = false;

		for (u32 run = 0; run < EE_RUNS; run++)
			progress = progress || (stage->enabled[run] && ee_stage_progress(stage->evolvers[run].best.fitness, last[run], stage->evolvers[run].max_correct));

		u32 found = ee_cegis_epoch(stage, name);

		stale = progress || found > 0 ? 0 : stale + 1;

		if (stage->epoch_hook != NULL && stage->epoch_hook(stage, name, done + EE_EPOCH, done + EE_EPOCH < stage->generations ? EE_HOOK_EPOCH : EE_HOOK_LAST))
			stale = 0;

		if (EE_PATIENCE > 0 && stale >= EE_PATIENCE && done + EE_EPOCH < stage->generations)
		{
			printf("%s: stopped at %llu of %llu, no progress for %u epochs\n", name, (unsigned long long)(done + EE_EPOCH), (unsigned long long)stage->generations, stale);
			ee_dash_event("%s stopped at %llu: no progress for %u epochs", name, (unsigned long long)(done + EE_EPOCH), stale);
			break;
		}

		if (EE_UNSOLVED_FANOUT && done + EE_EPOCH < stage->generations)
			ee_unsolved_fanout(stage, name);

		if (done + EE_EPOCH < stage->generations && EE_MIGRANTS > 0 && !(EE_GATE_NO_MIGRATE && stage->traces[0].stage == 'n'))
			ee_migrate(stage);

		for (u32 run = 0; run < EE_RUNS; run++)
		{
			last[run]          = stage->evolvers[run].best.fitness;
			stage->guard[run]  = stage->guard[run] > 0 ? stage->guard[run] - 1 : 0;
		}
	}

	if (stage->epoch_hook != NULL)
		stage->epoch_hook(stage, name, 0, EE_HOOK_END);

	u32 seeded   = 0;
	u32 improved = 0;
	u64 before   = 0;
	u64 after    = 0;
	u32 kicks    = 0;
	u32 rescues  = 0;
	u32 debts    = 0;
	u32 used     = 0;
	u32 repaid   = 0;
	u32 returned = 0;
	u32 rotated  = 0;
	u64 depth    = 0;
	u32 directs  = 0;
	u32 accepted = 0;
	u32 gains    = 0;
	u32 copies   = 0;
	u32 beaten   = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		const Evolver* ev = &stage->evolvers[run];

		if (!stage->enabled[run])
			continue;

		kicks    += ev->kicks;
		rescues  += ev->rescues;
		debts    += ev->debts;
		used     += ev->debt_spent > 0;
		repaid   += ev->repaid;
		returned += ev->returned;
		rotated  += ev->rotated;
		depth     = ev->debt_depth > depth ? ev->debt_depth : depth;
		directs  += ev->directs;
		accepted += ev->direct_accepted;
		gains    += ev->direct_gains;
		copies   += ev->fan_copies;
		beaten   += ev->fan_gains;

		if (start[run].correct != ev->max_correct)
			continue;

		seeded   += 1;
		improved += ev->best.fitness.cost < start[run].cost;
		before   += start[run].cost;
		after    += ev->best.fitness.cost;
	}

	if (kicks > 0)
	{
		printf("%s: kicks %u, new best after a kick on a solved run %u\n", name, kicks, rescues);
		ee_dash_event("%s: %u kicks, %u led to a new best", name, kicks, rescues);
	}

	if (debts > 0)
	{
		printf("%s: debts %u, runs that used credit %u, repaid after credit %u, returned at term %u, settled by rotation %u, deepest %llu\n", name, debts, used, repaid, returned, rotated, (unsigned long long)depth);
		ee_dash_event("%s: %u debts, %u repaid after credit, %u returned, deepest %llu", name, debts, repaid, returned, (unsigned long long)depth);
	}

	if (directs > 0)
		printf("%s: directed mutations %u, accepted %u, more correct bits %u\n", name, directs, accepted, gains);

	if (copies > 0)
		printf("%s: unsolved fan-out copies %u, copies that beat their leader %u\n", name, copies, beaten);

	printf("%s: migrations %u\n", name, stage->migrations);

	if (seeded > 0)
		printf("%s: %u solved at start, %u got cheaper, mean cost %.1f -> %.1f " EE_COST_UNIT "\n", name, seeded, improved, (f64)before / seeded, (f64)after / seeded);

	stage->improved = improved;

	return improved;
}

static void ee_stage_setup(StageRuns* stage, const Problem* problem, const Library* library, u32 round, char tag, u64 generations)
{
	memset(stage, 0, sizeof(*stage));

	stage->generations = generations;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		Trace trace = { problem, library, round, run, tag, 0 };

		stage->traces[run]  = trace;
		stage->lineage[run] = run;
		stage->guard[run]   = ee_fan_guard[run];
	}
}

static u32 ee_stage_cap(u32 known, u32 node_count, bool gates)
{
	if (known != UINT32_MAX && EE_FREE_COST_CAP > 0.0)
		return (u32)(EE_FREE_COST_CAP * known + 0.5);

	if (gates && EE_FREE_COST_EMPTY > 0.0)
		return (u32)(EE_FREE_COST_EMPTY * node_count + 0.5);

	return 0;
}

typedef struct BodyJob
{
	const Library* library;
	const Task*    task;
	u32            module;
	u32            attempt;
	u32            series;
	u32            nodes;
	u64            seed;
	bool           correct;
	u32            cost;
	Netlist        body;
} BodyJob;

static void ee_body_hook(void* user, u64 generation, const Individual* parent, u32 node_count, bool improved)
{
	BodyJob* job = (BodyJob*)user;

	(void)node_count;

	if (improved || generation % EE_DASH_EVERY == 0)
		ee_dash_point(job->series, generation, parent->fitness.correct, job->task->output_bits * job->task->rows, parent->fitness.cost, improved || generation % EE_TRACE_EVERY == 0);
}

static void ee_body_job(void* context, u32 index)
{
	BodyJob*      job    = &((BodyJob*)context)[index];
	const Module* module = &job->library->modules[job->module];
	Individual    result = ee_evolve(job->task, job->library, job->module, job->nodes, EE_BODY_GENERATIONS, job->seed, &module->body, false, NULL, ee_body_hook, job);

	job->correct = result.fitness.correct == job->task->output_bits * job->task->rows;
	job->cost    = result.fitness.cost;

	if (job->correct)
		ee_individual_netlist(&job->body, &result, job->task, job->nodes, job->library);

	ee_individual_free(&result);
}

static void ee_optimize_bodies(Library* library, const u32* added, u32 added_count, u32 round)
{
	static BodyJob jobs[EE_ADD_PER_ROUND * EE_BODY_ATTEMPTS];

	Task tasks[EE_ADD_PER_ROUND];
	bool used[EE_ADD_PER_ROUND] = { false };
	u32  count = 0;

	if (ee_dash_skipping())
		return;

	for (u32 i = 0; i < added_count; i++)
	{
		const Module* module = &library->modules[added[i]];

		if (module->input_bits > EE_TASK_MAX_BITS)
			continue;

		tasks[i] = ee_task_from_module(module);
		used[i]  = true;

		for (u32 a = 0; a < EE_BODY_ATTEMPTS; a++)
		{
			BodyJob* job = &jobs[count];

			memset(job, 0, sizeof(*job));

			job->library = library;
			job->task    = &tasks[i];
			job->module  = added[i];
			job->attempt = a;
			job->series  = count;
			job->nodes   = module->body.node_count + 12;
			job->seed    = ee_seed(round, added[i] * 16 + a, 0xB0D1);

			count++;
		}
	}

	ee_dash_begin(EE_CHART_BODY, count, EE_BODY_GENERATIONS);

	for (u32 j = 0; j < count; j++)
	{
		char label[24];
		u32  group = 0;

		for (u32 i = 0; i < added_count; i++)
			if (added[i] == jobs[j].module)
				group = i;

		snprintf(label, sizeof(label), "%.14s #%u", library->modules[jobs[j].module].name, jobs[j].attempt);
		ee_dash_label(j, label, group);
	}

	if (count > 0)
		ee_parallel(count, ee_body_job, jobs);

	u32 first_changed = library->count;

	for (u32 i = 0; i < added_count; i++)
	{
		if (!used[i])
			continue;

		Module*  module = &library->modules[added[i]];
		BodyJob* best   = NULL;

		for (u32 j = 0; j < count; j++)
			if (jobs[j].module == added[i] && jobs[j].correct && (best == NULL || jobs[j].cost < best->cost))
				best = &jobs[j];

		Netlist* body = (Netlist*)malloc(sizeof(Netlist));
		u32      cost = module->cost;

		assert(body != NULL);

		*body = best != NULL && best->cost < module->cost ? best->body : module->body;
		cost  = best != NULL && best->cost < module->cost ? best->cost : module->cost;

		bool exact = EE_LOCAL_SAT && ee_net_flat(body) && ee_local_run(body, &tasks[i], NULL, NULL, ee_parallel) && ee_net_correct(body, library, &tasks[i]) && ee_net_cost(body, library) < cost;

		if (!exact)
			*body = best != NULL && best->cost < module->cost ? best->body : module->body;

		if (exact || cost < module->cost)
		{
			u32 before = module->cost;

			module->body = *body;
			first_changed = added[i] < first_changed ? added[i] : first_changed;

			ee_module_finalize(library, added[i]);

			printf("optimized %-16s cost %u -> %u (%s)\n", module->name, before, module->cost, exact ? "SAT" : "evolution");
			ee_dash_event("optimized %s: %u -> %u " EE_COST_UNIT " (%s)", module->name, before, module->cost, exact ? "SAT" : "evolution");
			ee_dash_optimized(module->name, before, module->cost);
		}
		else
			ee_dash_event("%s body kept at %u " EE_COST_UNIT, module->name, module->cost);

		free(body);

		ee_task_free(&tasks[i]);
	}

	for (u32 i = first_changed + 1; i < library->count; i++)
		ee_module_finalize(library, i);
}

static void ee_library_uses(const Library* library, const Netlist* seeds, const bool* valid, u32* uses)
{
	for (u32 i = 0; i < library->count; i++)
	{
		uses[i] = 0;

		for (u32 run = 0; run < EE_RUNS; run++)
			if (valid[run])
				uses[i] += ee_net_count_function(&seeds[run], i);
	}
}

static void ee_trace_library(const Problem* problem, u32 round, const Library* library, const u32* uses)
{
	if (ee_trace_index == NULL)
		return;

	for (u32 i = 0; i < library->count; i++)
	{
		const Module* module = &library->modules[i];

		fprintf(ee_trace_index, "L %s_r%u %s %u %u %u %u %u\n", problem->name, round, module->name, module->level, module->cost, module->input_bits, module->output_bits, uses[i]);
	}

	fflush(ee_trace_index);
}

static Netlist ee_best_net;
static bool    ee_best_valid;
static char    ee_best_title[128];
static Netlist ee_task_best;
static u32     ee_task_best_cost = UINT32_MAX;

static bool ee_seed_valid[EE_RUNS];
static bool ee_seed_flat;
static bool ee_module_gain = true;

static s32 ee_library_named(const Library* library, const char* name)
{
	for (u32 i = 0; i < library->count; i++)
		if (strcmp(library->modules[i].name, name) == 0)
			return (s32)i;

	return -1;
}

static Ref ee_seed_node(Netlist* net, s32 function, Ref a, Ref b, Ref c, u32 arity)
{
	Ref inputs[3] = { a, b, c };

	return ee_ref(ee_net_add(net, (u32)function, arity, inputs), 0, 0);
}

static bool ee_seed_multiplier(Netlist* net, const Library* library, u32 bits)
{
	s32 and_gate = ee_library_named(library, "AND");
	s32 half     = ee_library_named(library, "HA");
	s32 full     = ee_library_named(library, "FA");
	u8  inputs[2]  = { (u8)bits, (u8)bits };
	u8  outputs[1] = { (u8)(2 * bits) };
	Ref zero       = ee_ref(EE_REF_ZERO, 0, 0);
	Ref acc[EE_MAX_WIDTH];
	Ref carry      = zero;

	if (and_gate < 0 || half < 0 || full < 0 || bits < 2 || 2 * bits > EE_MAX_WIDTH)
		return false;

	ee_net_init(net, 2, inputs, 1, outputs);

	for (u32 j = 0; j < bits; j++)
		acc[j] = ee_seed_node(net, and_gate, ee_ref(0, 0, j), ee_ref(1, 0, 0), zero, 2);

	net->outputs[0] = acc[0];

	for (u32 j = 0; j + 1 < bits; j++)
		acc[j] = acc[j + 1];

	acc[bits - 1] = zero;

	for (u32 i = 1; i < bits; i++)
	{
		Ref sum[EE_MAX_WIDTH];

		carry = zero;

		for (u32 k = 0; k < bits; k++)
		{
			Ref product = ee_seed_node(net, and_gate, ee_ref(0, 0, k), ee_ref(1, 0, i), zero, 2);
			Ref other   = acc[k].id == EE_REF_ZERO ? carry : acc[k];
			Ref node;

			if (carry.id == EE_REF_ZERO || acc[k].id == EE_REF_ZERO)
				node = ee_seed_node(net, half, other, product, zero, 2);
			else
				node = ee_seed_node(net, full, acc[k], product, carry, 3);

			sum[k] = node;
			carry  = ee_ref(node.id, 1, 0);
		}

		net->outputs[i] = sum[0];

		for (u32 k = 0; k + 1 < bits; k++)
			acc[k] = sum[k + 1];

		acc[bits - 1] = carry;
	}

	for (u32 k = 0; k < bits; k++)
		net->outputs[bits + k] = acc[k];

	return ee_net_sort(net);
}

static bool ee_net_fits(const Netlist* net, const Task* task)
{
	if (net->input_count != task->input_count || net->output_port_count != task->output_port_count)
		return false;

	for (u32 i = 0; i < net->input_count; i++)
		if (net->input_widths[i] != task->input_widths[i])
			return false;

	for (u32 p = 0; p < net->output_port_count; p++)
		if (net->output_widths[p] != task->output_widths[p])
			return false;

	return true;
}

static void ee_local_log(void* user, const char* text)
{
	u32 run = *(const u32*)user;

	printf("local SAT run %u: %s\n", run, text);
	ee_dash_event("run %u: %s", run, text);
}

static bool ee_sat_accept(Netlist* net, Netlist* result, bool changed, const Problem* problem, const Library* library, u32 run)
{
	const Task* task   = &problem->task;
	u32         total  = task->output_bits * task->rows;
	u32         before = ee_net_score(net, library, task);
	u32         cost   = ee_net_cost(net, library);
	u32         after  = changed ? ee_net_score(result, library, task) : before;
	bool better  = changed && (after > before || (after == before && ee_net_cost(result, library) < cost));

	if (better && after == total && ee_sampling(problem))
	{
		s32 status = ee_prove(problem, library, result);

		better = status == EE_MITER_EQUAL || (status == EE_MITER_UNKNOWN && !(before == total && ee_prove(problem, library, net) == EE_MITER_EQUAL));

		if (!better)
		{
			printf("local SAT run %u: pass reverted, %s\n", run, status == EE_MITER_DIFFER ? "counterexample added to the sample" : "result not proven");
			ee_dash_event("run %u: SAT pass reverted, %s", run, status == EE_MITER_DIFFER ? "counterexample found" : "result not proven");
		}
	}

	if (better)
	{
		printf("local SAT run %u: %u -> %u wrong bits, %u -> %u " EE_COST_UNIT "\n", run, total - before, total - after, cost, ee_net_cost(result, library));
		ee_dash_event("run %u: %u -> %u wrong bits, %u -> %u " EE_COST_UNIT, run, total - before, total - after, cost, ee_net_cost(result, library));
		ee_dash_live_set(run, result, after, total, ee_net_cost(result, library));

		*net = *result;
	}

	return better;
}

static bool ee_local_sat(Netlist* net, const Problem* problem, const Library* library, u32 run)
{
	if (!ee_net_flat(net))
		return false;

	Netlist* result = (Netlist*)malloc(sizeof(Netlist));

	assert(result != NULL);

	*result = *net;

	bool changed = ee_local_run(result, &problem->task, ee_local_log, &run, ee_parallel);
	bool better  = ee_sat_accept(net, result, changed, problem, library, run);

	free(result);

	return better;
}

static bool ee_net_same(const Netlist* a, const Netlist* b)
{
	return a->node_count == b->node_count && a->output_count == b->output_count && memcmp(a->nodes, b->nodes, a->node_count * sizeof(NetNode)) == 0 && memcmp(a->outputs, b->outputs, a->output_count * sizeof(Ref)) == 0;
}

static bool ee_sat_order_before(const Netlist* a, const Netlist* b, const Library* library, const Task* task)
{
	u32 score_a = ee_net_score(a, library, task);
	u32 score_b = ee_net_score(b, library, task);

	if (score_a != score_b)
		return score_a > score_b;

	return ee_net_cost(a, library) < ee_net_cost(b, library);
}

typedef struct SatJob
{
	const Problem* problem;
	const Library* library;
	Netlist*       nets;
	u32            runs[EE_RUNS];
	u32            count;
	u32            workers;
	u32            order[EE_RUNS];
	Netlist*       results;
	bool           changed[EE_RUNS];
	bool           visited[EE_RUNS];
	bool           repair;
	bool           inner;
	clock_t        end;
} SatJob;

static void ee_sat_job(void* context, u32 index)
{
	SatJob* job = (SatJob*)context;
	u32     run = job->runs[index];

	ee_local_sat(&job->nets[run], job->problem, job->library, run);
}

static clock_t ee_sat_share(const SatJob* job, u32 index, clock_t now)
{
	clock_t left  = job->end - now;
	u32     rest  = job->count - index;
	u32     slots = rest < job->workers ? rest : job->workers;
	clock_t floor = (clock_t)EE_SAT_MIN_SHARE * CLOCKS_PER_SEC;

	assert(rest > 0 && slots > 0);

	clock_t share = (clock_t)((f64)left * slots / rest);

	share = index == 0 && !job->repair ? 2 * share : share;
	share = share < floor ? floor : share;
	share = share > left ? left : share;

	return now + share;
}

static void ee_sat_phase_job(void* context, u32 index)
{
	SatJob*        job     = (SatJob*)context;
	u32            slot    = job->order[index];
	u32            run     = job->runs[slot];
	const Task*    task    = &job->problem->task;
	LocalParallel  inner   = job->inner ? ee_parallel : NULL;
	Netlist*       result  = &job->results[run];
	clock_t        now     = clock();

	if (ee_dash_skipping() || now >= job->end)
		return;

	clock_t deadline = ee_sat_share(job, index, now);

	if (job->inner)
		ee_local_deadline = deadline;

	*result               = job->nets[run];
	job->visited[run]     = true;

	if (job->repair)
	{
		u64 family = ee_fan_family[run] > 0 ? ee_fan_family[run] : EE_RUNS + 1 + run;

		job->changed[run] = ee_local_repair(result, task, ee_local_log, &job->runs[slot], family, deadline);

		if (job->changed[run] && clock() < deadline && ee_net_correct(result, job->library, task))
			ee_local_windows(result, task, ee_local_log, &job->runs[slot], inner, deadline);

		return;
	}

	job->changed[run] = ee_local_windows(result, task, ee_local_log, &job->runs[slot], inner, deadline);
}

static void ee_sat_phase(SatJob* job, const u32* slots, u32 count, bool repair, clock_t end, const char* label)
{
	clock_t start = clock();

	if (count == 0 || start >= end)
		return;

	job->count   = count;
	job->repair  = repair;
	job->end     = end;
	job->inner   = count < EE_SAT_ACROSS;
	job->workers = job->inner ? 1 : (count < EE_THREADS ? count : EE_THREADS);

	memcpy(job->order, slots, count * sizeof(u32));
	memset(job->changed, 0, sizeof(job->changed));
	memset(job->visited, 0, sizeof(job->visited));

	printf("sat stage:    %s, %u circuits, %s, %.0f s\n", label, count, job->inner ? "one at a time with parallel windows" : "one circuit per thread", (f64)(end - start) / CLOCKS_PER_SEC);

	if (job->inner)
	{
		for (u32 i = 0; i < count; i++)
			ee_sat_phase_job(job, i);

		ee_local_deadline = 0;
	}
	else
		ee_parallel(count, ee_sat_phase_job, job);

	u32 better = 0;

	for (u32 i = 0; i < count; i++)
	{
		u32 run = job->runs[slots[i]];

		if (job->visited[run])
			better += ee_sat_accept(&job->nets[run], &job->results[run], job->changed[run], job->problem, job->library, run);
	}

	printf("sat stage:    %s done, %u circuits improved   (%.2f s)\n", label, better, (f64)(clock() - start) / CLOCKS_PER_SEC);
}

static void ee_sat_phases(SatJob* job, u32 count, clock_t sat_start)
{
	const Library* library = job->library;
	const Task*    task    = &job->problem->task;
	u32            total   = task->output_bits * task->rows;
	u32            correct[EE_RUNS];
	u32            wrong[EE_RUNS];
	u32            a       = 0;
	u32            b       = 0;

	for (u32 c = 0; c < count && EE_SAT_REWRITE_FIRST && EE_REWRITE4 && !ee_dash_skipping(); c++)
	{
		u32 run    = job->runs[c];
		u32 before = ee_net_cost(&job->nets[run], library);

		if (ee_net_flat(&job->nets[run]) && ee_rewrite4_run(&job->nets[run], library, task))
			printf("local SAT run %u: rewrite4 %u -> %u " EE_COST_UNIT "\n", run, before, ee_net_cost(&job->nets[run], library));
	}

	for (u32 c = 0; c < count && EE_RESUB && !job->problem->sampled && !ee_dash_skipping(); c++)
	{
		u32 run    = job->runs[c];
		u32 before = ee_net_cost(&job->nets[run], library);

		if (ee_resub_run(&job->nets[run], library, task))
			printf("local SAT run %u: resub %u -> %u " EE_COST_UNIT "\n", run, before, ee_net_cost(&job->nets[run], library));
	}

	clock_t now = clock();
	clock_t end = now + (clock_t)EE_SAT_SECONDS * CLOCKS_PER_SEC;

	printf("sat stage:    rewrite4 on %u circuits   (%.2f s)\n", count, (f64)(now - sat_start) / CLOCKS_PER_SEC);

	for (u32 c = 0; c < count; c++)
	{
		u32 run = job->runs[c];

		if (!ee_net_flat(&job->nets[run]))
			continue;

		if (ee_net_score(&job->nets[run], library, task) == total)
			correct[a++] = c;
		else
			wrong[b++] = c;
	}

	job->results = (Netlist*)malloc(EE_RUNS * sizeof(Netlist));

	assert(job->results != NULL);

	ee_local_floor_clear();

	clock_t split = b > 0 && a > 0 ? now + (clock_t)(EE_SAT_SHARE * (f64)(end - now)) : end;

	ee_sat_phase(job, correct, a, false, split, "phase A, windows on correct circuits");
	ee_sat_phase(job, wrong, b, true, end, "phase B, patch on wrong circuits");

	for (u32 c = 0; c < count && EE_RESUB_AFTER && !ee_dash_skipping(); c++)
	{
		u32 run    = job->runs[c];
		u32 before = ee_net_cost(&job->nets[run], library);

		if (!ee_net_flat(&job->nets[run]))
			continue;

		bool resubbed  = EE_RESUB && !job->problem->sampled && ee_resub_run(&job->nets[run], library, task);
		bool rewritten = EE_REWRITE4 && ee_rewrite4_run(&job->nets[run], library, task);

		if (resubbed || rewritten)
			printf("local SAT run %u: after windows, resub and rewrite4 %u -> %u " EE_COST_UNIT "\n", run, before, ee_net_cost(&job->nets[run], library));
	}

	free(job->results);

	job->results = NULL;
}

static void ee_module_stage(StageRuns* stage, u32 round, const Problem* problem, const Library* library, const Netlist* seeds, bool has_seeds, Netlist* block_nets)
{
	const bool* seed_valid  = ee_seed_valid;
	const Task* task        = &problem->task;
	u32         max_correct = task->output_bits * task->rows;
	u32         block_size  = EE_NODES;

	for (u32 run = 0; run < EE_RUNS; run++)
		if (has_seeds && seed_valid[run] && seeds[run].node_count + 10 > block_size)
			block_size = seeds[run].node_count + 10;

	u32 first_block = EE_BLOCKS_ONLY && library->count > 1 ? 1 : 0;

	if (first_block > 0)
		ee_dash_event("module stage builds from %u blocks only, " EE_COST_UNIT " excluded", library->count - 1);

	ee_stage_setup(stage, problem, library, round, 'm', EE_GENERATIONS);
	ee_dash_stage(EE_STAGE_MODULE);
	ee_dash_begin(EE_CHART_ACCURACY, EE_RUNS, EE_GENERATIONS);
	ee_dash_live_begin(library, problem->input_names, problem->output_names);

	u32 hidden_total = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		bool seeded = has_seeds && seed_valid[run];

		stage->enabled[run] = true;

		ee_evolver_init(&stage->evolvers[run], task, library, first_block, library->count, block_size, ee_seed(round, run, 0), seeded ? &seeds[run] : NULL, false);

		stage->evolvers[run].cost_cap = ee_stage_cap(ee_task_best_cost, block_size, false);

		if (EE_DROPOUT > 0.0)
			hidden_total += ee_evolver_hide(&stage->evolvers[run], EE_DROPOUT, ee_seed(round, run, 0xD0D0), !seeded);
	}

	if (EE_DROPOUT > 0.0)
		ee_dash_event("module stage: dropout hides %.1f modules per run on average", (f64)hidden_total / EE_RUNS);

	ee_run_stage(stage, "module stage", EE_RUNS, true);

	u32 solved    = 0;
	u32 on_sample = 0;

	max_correct = task->output_bits * task->rows;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		Evolver*   ev     = &stage->evolvers[run];
		Individual parent = ee_evolver_finish(ev);

		ee_individual_netlist(&block_nets[run], &parent, task, block_size, library);

		on_sample += parent.fitness.correct == max_correct;
		solved    += parent.fitness.correct == max_correct && ee_verified(problem, library, &block_nets[run]);

		ee_individual_free(&parent);
	}

	if (ee_sampling(problem))
	{
		printf("module stage: solved %u / %u, correct on sample %u\n", solved, EE_RUNS, on_sample);
		ee_dash_event("module stage: %u of %u runs solved, %u correct on sample", solved, EE_RUNS, on_sample);

		ee_sample_update("module stage");
	}
	else
	{
		printf("module stage: solved %u / %u\n", solved, EE_RUNS);
		ee_dash_event("module stage: %u of %u runs solved", solved, EE_RUNS);
	}
}

static void ee_compress_sources(const Netlist* seeds, bool has_seeds, Netlist* block_nets, bool* source_ok)
{
	u32 valid[EE_RUNS];
	u32 count = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
		if (has_seeds && ee_seed_valid[run] && ee_net_flat(&seeds[run]))
			valid[count++] = run;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		source_ok[run] = count > 0;

		if (count > 0)
			block_nets[run] = seeds[ee_seed_valid[run] && ee_net_flat(&seeds[run]) ? run : valid[run % count]];
	}

	printf("module stage skipped: %u flat seeds in %u runs\n", count, count > 0 ? EE_RUNS : 0);
	ee_dash_event("module stage skipped: %u flat seeds", count);
}

static void ee_mine_stage(u32 round, const Problem* problem, Library* library, const Netlist* flat_nets, const Netlist* block_nets, u32 max_correct)
{
	const Task* task = &problem->task;

	if (ee_dash_skipping())
	{
		printf("mining and bodies skipped\n");
		return;
	}

	ee_dash_stage(EE_STAGE_MINE);

	PatternTable patterns = ee_patterns_new();
	u32          mine_score[EE_RUNS];
	u32          mine_cost[EE_RUNS];
	bool         mine_top[EE_RUNS] = { false };

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		mine_score[run] = ee_net_score(&flat_nets[run], library, task);
		mine_cost[run]  = ee_net_cost(&flat_nets[run], library);
	}

	for (u32 t = 0; t < EE_MINE_TOP; t++)
	{
		s32 best = -1;

		for (u32 run = 0; run < EE_RUNS; run++)
			if (!mine_top[run] && (best < 0 || mine_score[run] > mine_score[best] || (mine_score[run] == mine_score[best] && mine_cost[run] < mine_cost[best])))
				best = (s32)run;

		if (best >= 0)
			mine_top[best] = true;
	}

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		if (mine_top[run] || mine_score[run] == max_correct)
			ee_mine_netlist(&patterns, &flat_nets[run], library);

		if (!ee_net_flat(&block_nets[run]) && (mine_top[run] || ee_net_correct(&block_nets[run], library, task)))
			ee_mine_netlist(&patterns, &block_nets[run], library);
	}

	printf("mined %u distinct functions\n", patterns.count);

	u32 added[EE_ADD_PER_ROUND];
	u32 added_count = ee_mine_extend(library, &patterns, EE_ADD_PER_ROUND, added);

	ee_dash_event("mined %u distinct functions, added %u modules", patterns.count, added_count);

	for (u32 i = 0; i < added_count; i++)
	{
		const Module* module = &library->modules[added[i]];

		ee_dash_event("added %s: level %u, %u " EE_COST_UNIT ", %u>%u bits", module->name, module->level, module->cost, module->input_bits, module->output_bits);
	}

	ee_patterns_free(&patterns);
	ee_dash_library(library, NULL);

	ee_dash_stage(EE_STAGE_BODY);
	ee_optimize_bodies(library, added, added_count, round);
	ee_dash_library(library, NULL);
}

static void ee_prune_stage(Library* library, Netlist* seeds, const Netlist* block_nets, const Task* task)
{
	ee_dash_stage(EE_STAGE_PRUNE);

	Netlist* pool      = (Netlist*)malloc(2 * EE_RUNS * sizeof(Netlist));
	u32      pool_count = EE_RUNS;

	assert(pool != NULL);

	memcpy(pool, seeds, EE_RUNS * sizeof(Netlist));

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		if (ee_net_flat(&block_nets[run]) || !ee_net_correct(&block_nets[run], library, task))
			continue;

		pool[pool_count] = block_nets[run];
		ee_net_rewrite(&pool[pool_count++], library);
	}

	ee_library_prune(library, pool, pool_count);

	memcpy(seeds, pool, EE_RUNS * sizeof(Netlist));
	free(pool);
}

typedef struct FanOut
{
	u32  best;
	u32  tau;
	bool armed;
	f64  rho;
	u32  count;
} FanOut;

static FanOut ee_fan;

typedef struct FanRecord
{
	bool        open;
	const char* task;
	u32         round;
	u64         generation;
	u32         epoch;
	u32         index;
	u32         cone;
	f64         cone_mean;
	u32         thirds;
	u32         leaders;
	u32         found;
	u32         stall;
	u32         stall_next;
	u32         costs[EE_FANOUT_MAX_LEADERS];
	u32         best_before;
	u32         copies;
	u32         repaired;
	bool        copy[EE_RUNS];
	u32         epochs;
	u32         recover_epochs;
	u64         recover_generations;
	u32         after[3];
	u32         best_min;
	f64         fan_seconds;
	f64         wall_seconds;
	clock_t     start;
} FanRecord;

typedef struct FanEvent
{
	u32       best;
	u32       stall;
	u32       wait;
	bool      recovered;
	u32       waited;
	bool      copy[EE_RUNS];
	u32       copies;
	u32       count;
	FanRecord records[EE_FANOUT_OPEN];
} FanEvent;

static FanEvent ee_fan_event;

static void ee_fanout_reset(void)
{
	ee_fan.best  = UINT32_MAX;
	ee_fan.tau   = 0;
	ee_fan.armed = false;
	ee_fan.rho   = EE_FANOUT_RHO;
	ee_fan.count = 0;

	memset(ee_fan_family, 0, sizeof(ee_fan_family));
	memset(ee_fan_guard, 0, sizeof(ee_fan_guard));

	for (u32 i = 0; i < EE_FANOUT_OPEN; i++)
		assert(!ee_fan_event.records[i].open);

	memset(&ee_fan_event, 0, sizeof(ee_fan_event));

	ee_fan_event.best      = UINT32_MAX;
	ee_fan_event.wait      = EE_FANOUT_STALL;
	ee_fan_event.recovered = true;
}

static u32 ee_fanout_copy(Netlist* net, const Task* task, const Library* library, u32 round, u32 run, f64 rho)
{
	u32 node_count = net->node_count;

	if (node_count == 0)
		return 0;

	bool        flat     = EE_FANOUT_FLAT && ee_net_flat(net);
	u32         allowed  = EE_COMPRESS_CYCLES || flat ? 1 : library->count;
	u64         rng      = ee_seed(round, run, 0xFA40);
	u64         hide_rng = ee_seed(round + 1, run, 0xD0D0);
	Genome      genome   = ee_genome_new(node_count, task->output_bits);
	Shape*      shapes   = ee_shapes_new(library);
	u8*         active   = (u8*)calloc(node_count, sizeof(u8));
	u8*         cone     = (u8*)calloc(node_count, sizeof(u8));
	ModuleStats stats;

	assert(active != NULL && cone != NULL);

	memset(&stats, 0, sizeof(stats));

	if (EE_DROPOUT > 0.0 && !EE_COMPRESS_CYCLES && !flat)
		ee_hide_modules(&stats, library, 0, allowed, EE_DROPOUT, &hide_rng);

	ee_net_to_genome(net, library, &genome, node_count, 0, allowed, &rng);

	u32 count = ee_mark_active(&genome, active, task, node_count, shapes);
	u32 size  = 0;

	if (flat)
	{
		u32 target = (u32)(rho * count + 0.5);

		target = target < 1 ? 1 : target;
		target = target > EE_FANOUT_CONE ? EE_FANOUT_CONE : target;
		size   = ee_output_cone_kick(&genome, active, task, node_count, library, 0, allowed, &stats, NULL, target, cone, &rng);
	}
	else
		size = ee_cone_kick(&genome, active, task, node_count, library, 0, allowed, &stats, rho, cone, &rng);

	ee_mark_active(&genome, active, task, node_count, shapes);
	ee_net_from_genome(net, &genome, active, task->input_count, task->input_widths, node_count, task->output_port_count, task->output_widths, library);
	ee_net_compact(net);

	ee_genome_free(&genome);
	free(shapes);
	free(active);
	free(cone);

	return size;
}

typedef struct RepairJob
{
	const Problem* problem;
	const Library* library;
	Netlist*       nets;
	u32            runs[EE_RUNS];
	u32            count;
	clock_t        end;
} RepairJob;

static void ee_repair_job(void* context, u32 index)
{
	RepairJob*  job  = (RepairJob*)context;
	u32         run  = job->runs[index];
	const Task* task = &job->problem->task;
	clock_t     now  = clock();

	if (ee_dash_skipping() || now >= job->end || !ee_net_flat(&job->nets[run]))
		return;

	u32     rest     = job->count - index;
	u32     slots    = rest < EE_THREADS ? rest : EE_THREADS;
	clock_t deadline = now + (clock_t)((f64)(job->end - now) * slots / rest);

	ee_local_repair(&job->nets[run], task, ee_local_log, &job->runs[index], EE_LOCAL_NO_FAMILY, deadline);
}

static u32 ee_fanout_repair(const Problem* problem, const Library* library, Netlist* nets, const bool* broken)
{
	static RepairJob job;

	const Task* task  = &problem->task;
	u32         total = task->output_bits * task->rows;
	clock_t     start = clock();
	u32         fixed = 0;

	job.problem = problem;
	job.library = library;
	job.nets    = nets;
	job.count   = 0;
	job.end     = start + (clock_t)EE_FANOUT_REPAIR_SECONDS * CLOCKS_PER_SEC;

	for (u32 run = 0; run < EE_RUNS; run++)
		if (broken[run] && ee_net_score(&nets[run], library, task) + ee_patch_reach(total) >= total)
			job.runs[job.count++] = run;

	if (job.count > 0)
		ee_parallel(job.count, ee_repair_job, &job);

	for (u32 i = 0; i < job.count; i++)
		fixed += ee_net_correct(&nets[job.runs[i]], library, task);

	printf("fan-out repair: %u of %u broken copies correct after the patch   (%.2f s)\n", fixed, job.count, (f64)(clock() - start) / CLOCKS_PER_SEC);
	ee_dash_event("fan-out repair: %u of %u copies correct", fixed, job.count);

	return fixed;
}

static void ee_fanout_stage(u32 round, const Problem* problem, const Library* library, Netlist* seeds, s32 best_seed, const Netlist* flat_nets)
{
	const Netlist* flat   = flat_nets;
	const Netlist* source = EE_FANOUT_FLAT ? flat : seeds;
	u32            cost   = UINT32_MAX;
	bool           correct[EE_RUNS];

	memset(ee_fan_family, 0, sizeof(ee_fan_family));
	memset(ee_fan_guard, 0, sizeof(ee_fan_guard));

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		correct[run] = best_seed >= 0 && (!EE_FANOUT_FLAT || ee_net_flat(&source[run])) && ee_solution(problem, library, &source[run]);

		if (correct[run] && ee_net_cost(&source[run], library) < cost)
			cost = ee_net_cost(&source[run], library);
	}

	if (cost < ee_fan.best)
	{
		ee_fan.best  = cost;
		ee_fan.tau   = 0;
		ee_fan.armed = false;
		return;
	}

	ee_fan.tau++;

	if (ee_fan.armed && ee_fan.tau >= EE_FANOUT_ROUNDS)
	{
		ee_fan.armed = false;

		if (EE_FANOUT_GROWTH)
		{
			ee_fan.rho = ee_fan.rho * EE_FANOUT_GROW < EE_FANOUT_RHO_MAX ? ee_fan.rho * EE_FANOUT_GROW : EE_FANOUT_RHO_MAX;

			printf("fan-out gave no gain in %u rounds, rho -> %.3f\n", EE_FANOUT_ROUNDS, ee_fan.rho);
			ee_dash_event("fan-out gave no gain in %u rounds, rho -> %.3f", EE_FANOUT_ROUNDS, ee_fan.rho);
		}
		else
			printf("fan-out gave no gain in %u rounds, rho stays %.3f\n", EE_FANOUT_ROUNDS, ee_fan.rho);
	}

	if (cost == UINT32_MAX || ee_fan.tau < EE_FANOUT_ROUNDS || ee_dash_skipping())
		return;

	const Task* task    = &problem->task;
	Netlist*    leaders = (Netlist*)malloc(EE_FANOUT_LEADERS * sizeof(Netlist));
	u32         count   = 0;
	bool        broken[EE_RUNS];

	assert(leaders != NULL);

	while (count < EE_FANOUT_LEADERS)
	{
		s32 pick = -1;

		for (u32 run = 0; run < EE_RUNS; run++)
		{
			bool seen = false;

			for (u32 l = 0; l < count && !seen; l++)
				seen = ee_net_same(&leaders[l], &source[run]);

			if (!correct[run] || seen)
				continue;

			if (pick < 0)
			{
				pick = (s32)run;
				continue;
			}

			u32 run_cost  = ee_net_cost(&source[run], library);
			u32 pick_cost = ee_net_cost(&source[pick], library);

			if (run_cost < pick_cost || (run_cost == pick_cost && source[run].node_count < source[pick].node_count))
				pick = (s32)run;
		}

		if (pick < 0)
			break;

		leaders[count++] = source[pick];
	}

	assert(count > 0 && ee_net_cost(&leaders[0], library) == cost);

	printf("fan-out after round %u: tau %u, rho %.3f, %u leaders:", round, ee_fan.tau, ee_fan.rho, count);

	for (u32 l = 0; l < count; l++)
		printf(" %u", ee_net_cost(&leaders[l], library));

	printf(" " EE_COST_UNIT "\n");

	u32 cone_total = 0;

	for (u32 l = 0; l < count; l++)
	{
		u32 lo = l * EE_RUNS / count;
		u32 hi = (l + 1) * EE_RUNS / count;

		printf("  leader %u: %u " EE_COST_UNIT ", %u nodes, runs %u-%u, cones:", l, ee_net_cost(&leaders[l], library), leaders[l].node_count, lo, hi - 1);

		for (u32 run = lo; run < hi; run++)
		{
			seeds[run]         = leaders[l];
			ee_seed_valid[run] = true;
			broken[run]        = false;

			if (run == lo)
				continue;

			u32 size = ee_fanout_copy(&seeds[run], task, library, round, run, ee_fan.rho);

			cone_total         += size;
			broken[run]         = !ee_net_correct(&seeds[run], library, task);
			ee_fan_family[run]  = l + 1;
			ee_fan_guard[run]   = EE_MIGRATE_GUARD;

			printf(" %u", size);
		}

		printf("\n");
	}

	if (EE_FANOUT_FLAT && EE_FANOUT_REPAIR && EE_LOCAL_SAT && task->input_bits <= EE_TASK_MAX_BITS)
		ee_fanout_repair(problem, library, seeds, broken);

	for (u32 run = 0; run < EE_RUNS && EE_FANOUT_FLAT && !EE_COMPRESS_CYCLES; run++)
		ee_net_rewrite(&seeds[run], library);

	ee_dash_event("fan-out %u after round %u: %u leaders, best %u " EE_COST_UNIT ", rho %.2f, mean cone %.1f", ee_fan.count + 1, round, count, cost, ee_fan.rho, (f64)cone_total / (EE_RUNS - count));

	ee_fan.tau    = 0;
	ee_fan.armed  = true;
	ee_fan.count += 1;

	free(leaders);
}

static u32 ee_fanout_scatter(Evolver* dst, const Evolver* src, u32 target)
{
	assert(dst != src && dst->gates);

	ee_evolver_adopt(dst, src, 0.0);

	dst->parent.fitness = ee_evolver_evaluate(dst, &dst->parent);

	u32 size = target > 0 ? ee_output_cone_kick(&dst->parent.genome, dst->parent.active, dst->task, dst->node_count, dst->library, dst->first, dst->allowed, &dst->stats, NULL, target, dst->cone, &dst->rng) : 0;

	ee_evolver_reset(dst);

	dst->parent.fitness = ee_evolver_evaluate(dst, &dst->parent);

	ee_individual_copy(&dst->best, &dst->parent, dst->node_count, dst->task->output_bits);

	dst->solved_at = dst->best.fitness.correct == dst->max_correct ? dst->generation : EE_NOT_SOLVED;
	dst->fan_since = dst->generation;

	return size;
}

static void ee_fanout_load(Evolver* ev, const Netlist* net)
{
	assert(net->node_count <= ev->node_count && ee_net_flat(net));

	ee_net_to_genome(net, ev->library, &ev->parent.genome, ev->node_count, ev->first, ev->allowed, &ev->rng);
	ee_evolver_reset(ev);

	ev->parent.fitness = ee_evolver_evaluate(ev, &ev->parent);

	ee_individual_copy(&ev->best, &ev->parent, ev->node_count, ev->task->output_bits);

	ev->solved_at = ev->best.fitness.correct == ev->max_correct ? ev->generation : EE_NOT_SOLVED;
}

static u32 ee_fanout_need(u32 copies)
{
	u32 need = (u32)(EE_FANOUT_RECOVER * copies);

	return need + ((f64)need < EE_FANOUT_RECOVER * copies);
}

static u32 ee_fanout_correct(const StageRuns* stage, const bool* copy)
{
	u32 count = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
		count += copy[run] && stage->enabled[run] && stage->evolvers[run].best.fitness.correct == stage->evolvers[run].max_correct;

	return count;
}

static u64 ee_fanout_recovery(const StageRuns* stage, const FanRecord* record)
{
	u64 times[EE_RUNS];
	u32 count = 0;
	u32 need  = ee_fanout_need(record->copies);

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		const Evolver* ev = &stage->evolvers[run];

		if (!record->copy[run] || !stage->enabled[run] || ev->solved_at == EE_NOT_SOLVED)
			continue;

		u64 time = ev->solved_at > record->generation ? ev->solved_at - record->generation : 0;
		u32 j    = count++;

		while (j > 0 && times[j - 1] > time)
		{
			times[j] = times[j - 1];
			j--;
		}

		times[j] = time;
	}

	if (need == 0)
		return 0;

	return count >= need ? times[need - 1] : UINT64_MAX;
}

static void ee_csv_value(FILE* file, u64 value, u64 missing)
{
	if (value == missing)
		fputc(',', file);
	else
		fprintf(file, ",%llu", (unsigned long long)value);
}

static void ee_fanout_write(FanRecord* record)
{
	assert(record->open);

	record->open = false;

	FILE* file = _fsopen(EE_FANOUT_LOG, "a", _SH_DENYWR);

	if (file == NULL)
	{
		printf("fan-out log: cannot open %s\n", EE_FANOUT_LOG);
		return;
	}

	fseek(file, 0, SEEK_END);

	if (ftell(file) == 0)
		fprintf(file, "task,salt,index,round,generation,epoch,cone,cone_mean,fraction,leaders,leaders_found,stall,stall_next,leader_costs,best_before,copies,repaired,recover_epochs,recover_generations,best_1,best_2,best_4,best_min,breakthrough,fan_seconds,wall_seconds\n");

	fprintf(file, "%s,%u,%u,%u,%llu,%u,%u,%.2f,%u/3,%u,%u,%u,%u,", record->task, ee_salt, record->index, record->round, (unsigned long long)record->generation, record->epoch, record->cone, record->cone_mean, record->thirds, record->leaders, record->found, record->stall, record->stall_next);

	for (u32 l = 0; l < record->found; l++)
		fprintf(file, "%s%u", l == 0 ? "" : ";", record->costs[l]);

	fprintf(file, ",%u,%u,%u", record->best_before, record->copies, record->repaired);

	ee_csv_value(file, record->recover_epochs, UINT32_MAX);
	ee_csv_value(file, record->recover_generations, UINT64_MAX);

	for (u32 k = 0; k < 3; k++)
		ee_csv_value(file, record->after[k], UINT32_MAX);

	ee_csv_value(file, record->best_min, UINT32_MAX);

	if (record->best_min == UINT32_MAX)
		fputc(',', file);
	else
		fprintf(file, ",%u", record->best_min < record->best_before);

	if (record->epochs < EE_FANOUT_HORIZON)
		record->wall_seconds = (f64)(clock() - record->start) / CLOCKS_PER_SEC;

	fprintf(file, ",%.2f,%.2f\n", record->fan_seconds, record->wall_seconds);
	fclose(file);

	printf("fan-out log: %s round %u epoch %u, best %u -> %u after %u epochs\n", record->task, record->round, record->epoch, record->best_before, record->best_min, record->epochs);
}

static void ee_fanout_track(const StageRuns* stage, FanRecord* record, u32 best)
{
	if (!record->open)
		return;

	record->epochs   += 1;
	record->best_min  = best < record->best_min ? best : record->best_min;

	for (u32 k = 0, horizon = 1; k < 3; k++, horizon *= 2)
		if (record->epochs == horizon)
			record->after[k] = best;

	if (record->recover_epochs == UINT32_MAX && ee_fanout_correct(stage, record->copy) >= ee_fanout_need(record->copies))
	{
		record->recover_epochs      = record->epochs;
		record->recover_generations = ee_fanout_recovery(stage, record);
	}

	if (record->epochs == EE_FANOUT_HORIZON)
		record->wall_seconds = (f64)(clock() - record->start) / CLOCKS_PER_SEC;

	if (record->epochs >= EE_FANOUT_HORIZON && record->recover_epochs != UINT32_MAX)
		ee_fanout_write(record);
}

static u32 ee_stage_best(const StageRuns* stage)
{
	u32 best = UINT32_MAX;

	for (u32 run = 0; run < EE_RUNS; run++)
		if (stage->enabled[run] && stage->proven[run] && stage->evolvers[run].best.fitness.cost < best)
			best = stage->evolvers[run].best.fitness.cost;

	return best;
}

static bool ee_fanout_fire(StageRuns* stage, const char* name, u64 done, u32 best)
{
	FanEvent*      fan     = &ee_fan_event;
	const Problem* problem = stage->traces[0].problem;
	const Library* library = stage->traces[0].library;
	const Task*    task    = &problem->task;
	clock_t        start   = clock();
	u32            cone    = EE_FANOUT_CONE;
	u32            thirds  = EE_FANOUT_THIRDS;
	u32            lead    = EE_FANOUT_LEADERS;
	u32            next    = EE_FANOUT_STALL;

	assert(lead > 0 && lead <= EE_FANOUT_MAX_LEADERS);

	Netlist* nets   = (Netlist*)malloc(EE_RUNS * sizeof(Netlist));
	s32      leaders[EE_FANOUT_MAX_LEADERS];
	bool     candidate[EE_RUNS];
	bool     broken[EE_RUNS];
	bool     copy[EE_RUNS];
	u32      order[EE_RUNS];
	u32      count  = 0;
	u32      others = 0;

	assert(nets != NULL);

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		const Evolver* ev = &stage->evolvers[run];

		candidate[run] = stage->enabled[run] && ev->gates && stage->proven[run];
		broken[run]    = false;
		copy[run]      = false;

		if (candidate[run])
			ee_individual_netlist(&nets[run], &ev->best, ev->task, ev->node_count, library);
	}

	while (count < lead)
	{
		s32 pick = -1;

		for (u32 run = 0; run < EE_RUNS; run++)
		{
			bool seen = false;

			for (u32 l = 0; l < count && !seen; l++)
				seen = leaders[l] == (s32)run || ee_net_same(&nets[leaders[l]], &nets[run]);

			if (!candidate[run] || seen)
				continue;

			if (pick < 0 || ee_fitness_better(stage->evolvers[run].best.fitness, stage->evolvers[pick].best.fitness))
				pick = (s32)run;
		}

		if (pick < 0)
			break;

		leaders[count++] = pick;
	}

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		bool leader = false;

		for (u32 l = 0; l < count && !leader; l++)
			leader = leaders[l] == (s32)run;

		if (!stage->enabled[run] || !stage->evolvers[run].gates || leader)
			continue;

		u32 j = others++;

		while (j > 0 && ee_fitness_better(stage->evolvers[order[j - 1]].best.fitness, stage->evolvers[run].best.fitness))
		{
			order[j] = order[j - 1];
			j--;
		}

		order[j] = run;
	}

	u32 copies = (thirds * others + 2) / 3;

	if (count == 0 || copies == 0)
	{
		free(nets);
		return false;
	}

	assert(stage->evolvers[leaders[0]].best.fitness.cost == best);

	u32 cone_total = 0;

	for (u32 i = 0; i < copies; i++)
	{
		u32      run    = order[i];
		u32      from   = (u32)leaders[i % count];
		Evolver* ev     = &stage->evolvers[run];
		Evolver* src    = &stage->evolvers[from];
		u32      target = cone;

		cone_total         += ee_fanout_scatter(ev, src, target);
		broken[run]         = ev->best.fitness.correct != ev->max_correct;
		copy[run]           = true;
		stage->lineage[run] = stage->lineage[from];
		stage->guard[run]   = EE_MIGRATE_GUARD;
		stage->proven[run]  = false;
	}

	u32 wrong = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
		wrong += broken[run];

	if (EE_FANOUT_REPAIR && EE_LOCAL_SAT && wrong > 0 && task->input_bits <= EE_TASK_MAX_BITS)
	{
		for (u32 run = 0; run < EE_RUNS; run++)
			if (broken[run])
				ee_individual_netlist(&nets[run], &stage->evolvers[run].best, task, stage->evolvers[run].node_count, library);

		ee_fanout_repair(problem, library, nets, broken);

		for (u32 run = 0; run < EE_RUNS; run++)
			if (broken[run] && ee_net_flat(&nets[run]) && nets[run].node_count <= stage->evolvers[run].node_count && ee_net_correct(&nets[run], library, task))
				ee_fanout_load(&stage->evolvers[run], &nets[run]);
	}

	for (u32 run = 0; run < EE_RUNS; run++)
		if (copy[run])
			ee_trace_hook(&stage->traces[run], stage->evolvers[run].generation, &stage->evolvers[run].best, stage->evolvers[run].node_count, true);

	u32 repaired = ee_fanout_correct(stage, copy);
	u32 slot     = 0;

	for (u32 i = 1; i < EE_FANOUT_OPEN && fan->records[slot].open; i++)
		if (!fan->records[i].open || fan->records[i].epochs > fan->records[slot].epochs)
			slot = i;

	if (fan->records[slot].open)
		ee_fanout_write(&fan->records[slot]);

	FanRecord* record = &fan->records[slot];

	memset(record, 0, sizeof(*record));

	record->open                = true;
	record->task                = problem->name;
	record->round               = stage->traces[0].round;
	record->generation          = stage->evolvers[order[0]].generation;
	record->epoch               = (u32)(done / EE_EPOCH);
	record->index               = fan->count + 1;
	record->cone                = cone;
	record->cone_mean           = (f64)cone_total / copies;
	record->thirds              = thirds;
	record->leaders             = lead;
	record->found               = count;
	record->stall               = fan->wait;
	record->stall_next          = next;
	record->best_before         = best;
	record->copies              = copies;
	record->repaired            = repaired;
	record->recover_epochs      = UINT32_MAX;
	record->recover_generations = UINT64_MAX;
	record->best_min            = UINT32_MAX;
	record->start               = start;

	for (u32 l = 0; l < count; l++)
		record->costs[l] = stage->evolvers[leaders[l]].best.fitness.cost;

	for (u32 k = 0; k < 3; k++)
		record->after[k] = UINT32_MAX;

	memcpy(record->copy, copy, sizeof(copy));

	if (repaired >= ee_fanout_need(copies))
	{
		record->recover_epochs      = 0;
		record->recover_generations = 0;
	}

	record->fan_seconds = (f64)(clock() - start) / CLOCKS_PER_SEC;

	printf("%s: event fan-out %u at epoch %u: S_fan %u, cone %u (mean %.1f), %u of %u runs, %u leaders:", name, fan->count + 1, record->epoch, fan->wait, cone, record->cone_mean, copies, others, count);

	for (u32 l = 0; l < count; l++)
		printf(" %u", record->costs[l]);

	printf(" " EE_COST_UNIT ", %u of %u copies correct, next S_fan %u   (%.2f s)\n", repaired, copies, next, record->fan_seconds);
	ee_dash_event("%s: event fan-out %u, cone %u, %u runs, %u leaders, best %u " EE_COST_UNIT ", %u of %u correct", name, fan->count + 1, cone, copies, count, best, repaired, copies);

	memcpy(fan->copy, copy, sizeof(copy));

	fan->copies     = copies;
	fan->recovered  = repaired >= ee_fanout_need(copies);
	fan->waited     = 0;
	fan->best       = best;
	fan->stall      = 0;
	fan->wait       = next;
	fan->count     += 1;

	free(nets);

	return true;
}

static bool ee_fanout_event(StageRuns* stage, const char* name, u64 done, u32 when)
{
	FanEvent* fan = &ee_fan_event;

	if (when == EE_HOOK_END)
	{
		for (u32 i = 0; i < EE_FANOUT_OPEN; i++)
			if (fan->records[i].open)
				ee_fanout_write(&fan->records[i]);

		return false;
	}

	u32 best = ee_stage_best(stage);

	for (u32 i = 0; i < EE_FANOUT_OPEN; i++)
		ee_fanout_track(stage, &fan->records[i], best);

	if (best == UINT32_MAX)
		return false;

	if (!fan->recovered)
	{
		u32 correct = ee_fanout_correct(stage, fan->copy);

		fan->waited += when == EE_HOOK_EPOCH;

		if (correct < ee_fanout_need(fan->copies) && fan->waited < EE_FANOUT_PATIENCE)
			return false;

		fan->recovered = true;
		fan->best      = best;
		fan->stall     = 0;

		printf("%s: fan-out %u %s, %u of %u copies correct, best %u " EE_COST_UNIT "\n", name, fan->count, correct < ee_fanout_need(fan->copies) ? "not recovered, waited long enough" : "recovered", correct, fan->copies, best);

		return false;
	}

	fan->stall = best < fan->best ? 0 : fan->stall + 1;
	fan->best  = best < fan->best ? best : fan->best;

	if (when != EE_HOOK_EPOCH || fan->stall < fan->wait || ee_dash_skipping())
		return false;

	return ee_fanout_fire(stage, name, done, best);
}

static void ee_run_round(u32 round, const Problem* problem, Library* library, Netlist* seeds, bool has_seeds, Netlist* block_nets, Netlist* flat_nets)
{
	bool* seed_valid = ee_seed_valid;
	static StageRuns stage;
	static Netlist   flat;

	const Task* task        = &problem->task;
	u32         max_correct = task->output_bits * task->rows;
	u32         uses[EE_MAX_MODULES];

	printf("=== %s, round %u\n", problem->name, round);
	ee_library_print(library);

	ee_dash_round(problem->name, round);
	ee_dash_library(library, NULL);

	clock_t start        = clock();
	bool    module_stage = !EE_COMPRESS_CYCLES || (round == 1 && !(has_seeds && ee_seed_flat));
	bool    all_solved   = has_seeds;
	bool    source_ok[EE_RUNS];

	ee_round_migrations = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		source_ok[run] = module_stage;
		all_solved     = all_solved && seed_valid[run] && ee_net_correct(&seeds[run], library, task);
	}

	bool skip_module = module_stage && all_solved && ((EE_MODULE_SKIP == 2 && !ee_module_gain) || EE_SKIP_SOLVED_FLAT);

	if (skip_module)
	{
		for (u32 run = 0; run < EE_RUNS; run++)
		{
			block_nets[run] = seeds[run];
			source_ok[run]  = true;
		}

		printf("module stage skipped: all %u seeds solved%s\n", EE_RUNS, EE_SKIP_SOLVED_FLAT ? "" : ", the previous module stage made none cheaper");
		ee_dash_event("module stage skipped: all seeds solved");
	}
	else if (module_stage)
	{
		ee_module_stage(&stage, round, problem, library, seeds, has_seeds, block_nets);

		ee_module_gain = stage.improved > 0 || !all_solved;
	}
	else
		ee_compress_sources(seeds, has_seeds, block_nets, source_ok);

	f64 module_seconds = (f64)(clock() - start) / CLOCKS_PER_SEC;

	if (module_stage)
	{
		printf("module stage: %.2f s%s\n", module_seconds, all_solved ? ", all seeds were solved at start" : "");

		start = clock();
	}

	bool flat_ok[EE_RUNS];
	u32  flat_size = EE_FLAT_NODES;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		flat_ok[run] = source_ok[run] && ee_net_inline(&flat, &block_nets[run], library, -1) && flat.node_count + 10 <= EE_NET_CAPACITY;
		flat_nets[run] = flat_ok[run] ? flat : block_nets[run];

		if (flat_ok[run] && flat.node_count + 10 > flat_size)
			flat_size = flat.node_count + 10;
	}

	ee_stage_setup(&stage, problem, library, round, 'n', EE_FLAT_GENERATIONS);
	ee_dash_stage(EE_STAGE_GATE);
	ee_dash_begin(EE_CHART_COST, EE_RUNS, EE_FLAT_GENERATIONS);
	ee_dash_live_begin(library, problem->input_names, problem->output_names);

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		stage.enabled[run] = flat_ok[run];

		if (flat_ok[run])
		{
			ee_evolver_init(&stage.evolvers[run], task, library, 0, 1, flat_size, ee_seed(round, run, 0xF1A7), &flat_nets[run], false);

			stage.evolvers[run].cost_cap = ee_stage_cap(ee_task_best_cost, flat_size, true);
		}
	}

	if (EE_FANOUT && EE_FANOUT_EVENT)
		stage.epoch_hook = ee_fanout_event;

	ee_run_stage(&stage, "gate stage", EE_EXPLORERS, EE_EXPLORE_SOLVED);

	u32 flat_solved = 0;
	s32 best_flat   = -1;
	u32 flat_sample = 0;

	max_correct = task->output_bits * task->rows;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		if (!flat_ok[run])
			continue;

		Individual parent = ee_evolver_finish(&stage.evolvers[run]);

		ee_individual_netlist(&flat_nets[run], &parent, task, flat_size, library);

		flat_sample += parent.fitness.correct == max_correct;

		if (parent.fitness.correct == max_correct && ee_verified(problem, library, &flat_nets[run]))
		{
			flat_solved++;

			if (best_flat < 0 || ee_net_cost(&flat_nets[run], library) < ee_net_cost(&flat_nets[best_flat], library))
				best_flat = (s32)run;
		}

		ee_individual_free(&parent);
	}

	f64 seconds = (f64)(clock() - start) / CLOCKS_PER_SEC;

	printf("gate stage:   solved %u / %u", flat_solved, EE_RUNS);

	if (best_flat >= 0)
		printf(", best %u " EE_COST_UNIT, ee_net_cost(&flat_nets[best_flat], library));

	if (ee_sampling(problem))
		printf(", correct on sample %u", flat_sample);

	printf("   (%.2f s)\n", seconds);

	if (ee_sampling(problem))
	{
		ee_sample_update("gate stage");

		max_correct = task->output_bits * task->rows;
	}

	if (best_flat >= 0)
		ee_dash_event("gate stage: %u of %u solved, best %u " EE_COST_UNIT, flat_solved, EE_RUNS, ee_net_cost(&flat_nets[best_flat], library));
	else
		ee_dash_event("gate stage: no run solved");

	f64 sat_seconds = 0.0;

	if (EE_LOCAL_SAT && !ee_dash_skipping() && task->input_bits <= EE_TASK_MAX_BITS && (problem->minimum == 0 || best_flat < 0 || ee_net_cost(&flat_nets[best_flat], library) > problem->minimum))
	{
		clock_t sat_start = clock();
		SatJob  job       = { problem, library, flat_nets, { 0 } };
		u32     count     = 0;

		ee_dash_stage(EE_STAGE_SAT);

		s32 twin[EE_RUNS];

		for (u32 run = 0; run < EE_RUNS; run++)
		{
			twin[run] = -1;

			if (!flat_ok[run] || ee_net_score(&flat_nets[run], library, task) + EE_LOCAL_SAT_WRONG < max_correct)
				continue;

			for (u32 j = 0; j < count && twin[run] < 0; j++)
				if (ee_net_same(&flat_nets[job.runs[j]], &flat_nets[run]))
					twin[run] = (s32)job.runs[j];

			if (twin[run] < 0)
				job.runs[count++] = run;
		}

		printf("sat stage:    %u distinct circuits\n", count);
		ee_dash_event("sat stage: %u distinct circuits", count);

		for (u32 i = 1; i < count; i++)
		{
			u32 item = job.runs[i];
			u32 j    = i;

			while (j > 0 && ee_sat_order_before(&flat_nets[item], &flat_nets[job.runs[j - 1]], library, task))
			{
				job.runs[j] = job.runs[j - 1];
				j--;
			}

			job.runs[j] = item;
		}

		if (EE_SAT_PHASES)
			ee_sat_phases(&job, count, sat_start);
		else
		{
			ee_local_deadline = sat_start + (clock_t)EE_SAT_SECONDS * CLOCKS_PER_SEC;

			for (u32 c = 0; c < count && !ee_dash_skipping() && clock() < ee_local_deadline; c++)
				ee_sat_job(&job, c);

			ee_local_deadline = 0;
		}

		ee_cache_save(EE_LOCAL_CACHE_PATH);

		for (u32 run = 0; run < EE_RUNS; run++)
			if (twin[run] >= 0)
				flat_nets[run] = flat_nets[twin[run]];

		flat_solved = 0;
		best_flat   = -1;
		flat_sample = 0;

		for (u32 run = 0; run < EE_RUNS; run++)
		{
			if (!flat_ok[run] || !ee_net_correct(&flat_nets[run], library, task))
				continue;

			flat_sample += 1;

			if (!ee_verified(problem, library, &flat_nets[run]))
				continue;

			flat_solved++;

			if (best_flat < 0 || ee_net_cost(&flat_nets[run], library) < ee_net_cost(&flat_nets[best_flat], library))
				best_flat = (s32)run;
		}

		printf("sat stage:    solved %u / %u", flat_solved, EE_RUNS);

		if (best_flat >= 0)
			printf(", best %u " EE_COST_UNIT, ee_net_cost(&flat_nets[best_flat], library));

		if (ee_sampling(problem))
			printf(", correct on sample %u", flat_sample);

		sat_seconds = (f64)(clock() - sat_start) / CLOCKS_PER_SEC;

		printf("   (%.2f s)\n", sat_seconds);

		if (ee_sampling(problem))
		{
			ee_sample_update("sat stage");

			max_correct = task->output_bits * task->rows;
		}

		if (best_flat >= 0)
			ee_dash_event("sat stage: %u of %u solved, best %u " EE_COST_UNIT, flat_solved, EE_RUNS, ee_net_cost(&flat_nets[best_flat], library));
	}

	if (best_flat >= 0 && ee_net_flat(&flat_nets[best_flat]) && ee_net_cost(&flat_nets[best_flat], library) < ee_task_best_cost)
	{
		ee_task_best      = flat_nets[best_flat];
		ee_task_best_cost = ee_net_cost(&flat_nets[best_flat], library);
	}

	if (best_flat >= 0)
	{
		char flat_path[96];

		snprintf(flat_path, sizeof(flat_path), "assets/%s_round_%u_flat.bin", problem->name, round);
		ee_net_dump(flat_path, &flat_nets[best_flat], problem->input_names, problem->output_names, library);
	}

	if (!EE_COMPRESS_CYCLES)
		ee_mine_stage(round, problem, library, flat_nets, block_nets, max_correct);

	if (!EE_COMPRESS_CYCLES)
		ee_dash_stage(EE_STAGE_REWRITE);

	u32 rewrites      = 0;
	u64 blocks_before = 0;
	u64 blocks_after  = 0;
	u32 rewritten     = 0;

	u32 scores[EE_RUNS];
	u32 costs[EE_RUNS];

	u32 correct_end = 0;
	u32 kept_broken = 0;
	u32 fan_correct = 0;
	u32 fan_total   = 0;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		scores[run]     = ee_net_score(&flat_nets[run], library, task);
		costs[run]      = ee_net_cost(&flat_nets[run], library);
		correct_end    += scores[run] == max_correct;
		fan_total      += ee_fan_family[run] > 0;
		fan_correct    += ee_fan_family[run] > 0 && scores[run] == max_correct;
	}

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		seed_valid[run]  = scores[run] == max_correct || (EE_KEEP_BROKEN && (ee_fan_family[run] > 0 || correct_end > 0));
		kept_broken     += seed_valid[run] && scores[run] != max_correct;
	}

	if (fan_total > 0)
		printf("fan-out copies: %u of %u correct at round end\n", fan_correct, fan_total);

	if (kept_broken > 0)
		printf("kept %u broken runs as seeds for the next round\n", kept_broken);

	for (u32 e = 0; e < EE_ELITES; e++)
	{
		s32 best = -1;

		for (u32 run = 0; run < EE_RUNS; run++)
		{
			if (seed_valid[run])
				continue;

			if (best < 0 || scores[run] > scores[best] || (scores[run] == scores[best] && costs[run] < costs[best]))
				best = (s32)run;
		}

		if (best < 0)
			break;

		seed_valid[best] = true;

		printf("kept unsolved run %d as seed: %u / %u bits, %u " EE_COST_UNIT "\n", best, scores[best], max_correct, costs[best]);

		if (e == 0)
		{
			char path[96];

			snprintf(path, sizeof(path), "assets/%s_round_%u_unsolved.bin", problem->name, round);
			ee_net_dump(path, &flat_nets[best], problem->input_names, problem->output_names, library);
		}
		ee_dash_event("kept unsolved run %d as seed: %u of %u bits wrong, %u " EE_COST_UNIT, best, max_correct - scores[best], max_correct, costs[best]);
	}

	bool skipping = ee_dash_skipping();

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		seeds[run] = flat_nets[run];

		if (!seed_valid[run] || EE_COMPRESS_CYCLES || skipping)
			continue;

		blocks_before += seeds[run].node_count;
		rewrites      += ee_net_rewrite(&seeds[run], library);
		blocks_after  += seeds[run].node_count;
		rewritten     += 1;
	}

	if (!EE_COMPRESS_CYCLES && !skipping)
	{
		printf("rewrote solutions: %u replacements\n", rewrites);

		if (rewritten > 0)
			ee_dash_event("rewrite: %u replacements, blocks per solution %.1f -> %.1f", rewrites, (f64)blocks_before / rewritten, (f64)blocks_after / rewritten);

		ee_library_uses(library, seeds, seed_valid, uses);
		ee_dash_library(library, uses);

		u32 before_prune = library->count;

		ee_prune_stage(library, seeds, block_nets, task);

		ee_dash_event("prune: %u modules removed, %u left", before_prune - library->count, library->count);
	}

	ee_library_uses(library, seeds, seed_valid, uses);
	ee_dash_library(library, uses);

	s32 best_seed = -1;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		bool correct = ee_solution(problem, library, &seeds[run]);

		if (!correct)
			continue;

		if (best_seed < 0)
		{
			best_seed = (s32)run;
			continue;
		}

		u32 cost      = ee_net_cost(&seeds[run], library);
		u32 best_cost = ee_net_cost(&seeds[best_seed], library);

		if (cost < best_cost || (cost == best_cost && seeds[run].node_count < seeds[best_seed].node_count))
			best_seed = (s32)run;
	}

	ee_best_valid = best_seed >= 0;

	if (best_seed >= 0)
	{
		ee_best_net = seeds[best_seed];

		snprintf(ee_best_title, sizeof(ee_best_title), "best %s: %u " EE_COST_UNIT " in %u blocks (round %u, run %d)", problem->name, ee_net_cost(&seeds[best_seed], library), seeds[best_seed].node_count, round, best_seed);
	}

	if (best_seed >= 0)
	{
		char path[96];

		snprintf(path, sizeof(path), "assets/%s_round_%u.bin", problem->name, round);
		ee_net_dump(path, &seeds[best_seed], problem->input_names, problem->output_names, library);
	}

	if (EE_FANOUT && !EE_FANOUT_EVENT)
		ee_fanout_stage(round, problem, library, seeds, best_seed, flat_nets);

	printf("ROUND %s %u best %u correct_end %u module_s %.2f gate_s %.2f sat_s %.2f migrations %u\n", problem->name, round, best_flat >= 0 ? ee_net_cost(&flat_nets[best_flat], library) : 0, correct_end, module_seconds, seconds, sat_seconds, ee_round_migrations);

	if (ee_sampling(problem))
		ee_sample_update("round end");

	ee_dump_library(library);
	ee_trace_library(problem, round, library, uses);
	ee_library_print(library);
	printf("\n");
}

static void ee_decompose_stage(const Problem* problem, const Library* library, DecomposeGroup* group, const Task* sub, u32 index)
{
	static StageRuns stage;
	static Netlist   net;
	static Netlist   flat;

	char    name[48];
	char    label[64];
	u32     max_correct = sub->output_bits * sub->rows;
	u32     first_block = EE_BLOCKS_ONLY && library->count > 1 ? 1 : 0;
	Problem part        = { name, *sub, body_inputs, body_outputs };

	snprintf(name, sizeof(name), "%s_g%u", problem->name, index);
	snprintf(label, sizeof(label), "decompose %s", name);

	bool sampled = EE_SAMPLE_FROM_BITS > 0 && sub->input_bits >= EE_SAMPLE_FROM_BITS && sub->rows == 1u << sub->input_bits;

	if (sampled)
	{
		size_t in_size  = (size_t)sub->input_bits * sub->words * sizeof(u64);
		size_t out_size = (size_t)sub->output_bits * sub->words * sizeof(u64);

		part.task.inputs  = (u64*)malloc(in_size);
		part.task.targets = (u64*)malloc(out_size);

		assert(part.task.inputs != NULL && part.task.targets != NULL);

		memcpy(part.task.inputs, sub->inputs, in_size);
		memcpy(part.task.targets, sub->targets, out_size);

		ee_table_keep(sub);
		ee_sample_open(&ee_sample, &part.task, NULL, library, EE_OMEGA_START, EE_OMEGA_LIMIT, ee_seed(0, index, 0x5A3F));

		part.sampled = true;

		printf("%s: sampled group, %u input bits, %u rows in the sample\n", name, sub->input_bits, part.task.rows);
	}

	ee_stage_setup(&stage, &part, library, 0, 'd', group->budget);
	ee_dash_stage(EE_STAGE_MODULE);
	ee_dash_begin(EE_CHART_ACCURACY, EE_RUNS, group->budget);
	ee_dash_live_begin(library, part.input_names, part.output_names);

	stage.stop_solved = true;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		stage.enabled[run] = true;

		ee_evolver_init(&stage.evolvers[run], &part.task, library, first_block, library->count, EE_NODES, ee_seed(0, run, 0xDEC0 + index), NULL, false);

		if (EE_DROPOUT > 0.0)
			ee_evolver_hide(&stage.evolvers[run], EE_DROPOUT, ee_seed(0, run, 0xDED0 + index), true);
	}

	ee_run_stage(&stage, label, EE_RUNS, true);

	u32 best_correct = 0;
	u32 best_cost    = UINT32_MAX;

	group->done = false;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		Individual parent = ee_evolver_finish(&stage.evolvers[run]);

		ee_individual_netlist(&net, &parent, &part.task, EE_NODES, library);
		ee_individual_free(&parent);

		if (!ee_flatten(&flat, &net, library) || !ee_net_flat(&flat))
			continue;

		u32 correct = ee_net_score(&flat, library, sub);
		u32 cost    = ee_net_cost(&flat, library);

		if (group->done && (correct < best_correct || (correct == best_correct && cost >= best_cost)))
			continue;

		*group->net  = flat;
		group->done  = true;
		best_correct = correct;
		best_cost    = cost;
	}

	if (sampled)
	{
		ee_sample_close(&ee_sample);
		ee_task_free(&part.task);
	}

	if (EE_DECOMPOSE_PATCH && EE_LOCAL_SAT && group->done && best_correct < max_correct && !ee_dash_skipping() && sub->input_bits <= EE_TASK_MAX_BITS)
	{
		u32     log_index = index;
		clock_t start     = clock();

		ee_local_deadline = start + (clock_t)EE_DECOMPOSE_SAT_SECONDS * CLOCKS_PER_SEC;

		if (ee_rewrite_local_run(group->net, sub, ee_local_log, &log_index, ee_parallel))
		{
			u32 correct = ee_net_score(group->net, library, sub);

			printf("%s: SAT on the unsolved group, %u -> %u wrong bits, %u -> %u " EE_COST_UNIT "   (%.2f s)\n", name, max_correct - best_correct, max_correct - correct, best_cost, ee_net_cost(group->net, library), (f64)(clock() - start) / CLOCKS_PER_SEC);

			best_correct = correct;
		}

		ee_local_deadline = 0;
	}

	group->solved = group->done && best_correct == max_correct;
	group->wrong  = group->done ? max_correct - best_correct : max_correct;
}

static bool ee_decompose_exact_timed(DecomposeGroup* group, const Task* sub, const Library* library)
{
	clock_t saved = ee_local_deadline;

	ee_local_deadline = clock() + (clock_t)EE_DECOMPOSE_SAT_SECONDS * CLOCKS_PER_SEC;

	bool solved = ee_decompose_exact(group, sub, library);

	ee_local_deadline = saved;

	return solved;
}

static void ee_decompose_log(void* user, const char* text)
{
	printf("%s chain: %s\n", (const char*)user, text);
}

static void ee_decompose_report(const Problem* problem, const Library* library, DecomposeGroup* group, u32 g, const char* method)
{
	group->cost = group->done ? ee_net_cost(group->net, library) : 0;

	printf("%s: group %u (|S| = %u, %u outputs, %s): %s, %u wrong bits, %u " EE_COST_UNIT "\n", problem->name, g, group->size, group->count, method, group->solved ? "solved" : "unsolved", group->wrong, group->cost);
	ee_dash_event("group %u, |S| = %u: %s, %u wrong bits, %u " EE_COST_UNIT, g, group->size, group->solved ? "solved" : "unsolved", group->wrong, group->cost);
}

static bool ee_decompose_chain_patch(Netlist* chain, const Task* task, const char* name, clock_t limit, bool give_up)
{
	LocalAig* aig = (LocalAig*)malloc(sizeof(LocalAig));

	assert(aig != NULL);

	ee_local_from_net(aig, chain);

	clock_t saved = ee_local_deadline;

	ee_local_deadline = limit;
	ee_local_give_up  = give_up;

	bool changed = ee_local_compact(aig) && ee_local_patch(aig, task, ee_decompose_log, (void*)name);

	ee_local_deadline = saved;
	ee_local_give_up  = true;

	if (changed)
		ee_local_to_net(chain, aig);

	free(aig);

	return changed;
}

static bool ee_decompose_chain_evolve(Netlist* chain, const Problem* problem, const Library* library, const Task* task, u32 output, u64 budget, bool modules)
{
	static StageRuns stage;
	static Netlist   net;
	static Netlist   flat;

	char    name[48];
	char    label[64];
	Problem part = { name, *task, problem->input_names, problem->output_names };
	u32     size = chain->node_count + 64 > EE_FLAT_NODES ? chain->node_count + 64 : EE_FLAT_NODES;

	if (size + 10 > EE_NET_CAPACITY)
		size = EE_NET_CAPACITY - 10;

	u32 first   = modules && EE_BLOCKS_ONLY && library->count > 1 ? 1 : 0;
	u32 allowed = modules ? library->count : 1;

	snprintf(name, sizeof(name), "%s_y%u", problem->name, output);
	snprintf(label, sizeof(label), "chain %s %s", modules ? "modules" : "gates", name);

	ee_stage_setup(&stage, &part, library, 0, modules ? 'd' : 'n', budget);
	ee_dash_stage(modules ? EE_STAGE_MODULE : EE_STAGE_GATE);
	ee_dash_begin(EE_CHART_ACCURACY, EE_RUNS, budget);
	ee_dash_live_begin(library, part.input_names, part.output_names);

	stage.stop_solved = true;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		stage.enabled[run] = true;

		ee_evolver_init(&stage.evolvers[run], task, library, first, allowed, size, ee_seed(output, run, modules ? 0xC4A2 : 0xC4A1), chain, false);

		if (!modules)
			stage.evolvers[run].cost_cap = ee_stage_cap(UINT32_MAX, size, true);
	}

	ee_run_stage(&stage, label, EE_EXPLORERS, EE_EXPLORE_SOLVED);

	u32  max_correct  = task->output_bits * task->rows;
	u32  best_correct = 0;
	u32  best_cost    = UINT32_MAX;
	bool found        = false;

	for (u32 run = 0; run < EE_RUNS; run++)
	{
		Individual parent = ee_evolver_finish(&stage.evolvers[run]);

		ee_individual_netlist(&net, &parent, task, size, library);
		ee_individual_free(&parent);

		if (!ee_flatten(&flat, &net, library) || !ee_net_flat(&flat))
			continue;

		u32 correct = ee_net_score(&flat, library, task);
		u32 cost    = ee_net_cost(&flat, library);

		if (correct < best_correct || (correct == best_correct && cost >= best_cost))
			continue;

		*chain       = flat;
		best_correct = correct;
		best_cost    = cost;
		found        = true;
	}

	return found && best_correct == max_correct;
}

static void ee_decompose_chain_compress(Netlist* chain, const Library* library, const Task* task, const char* name)
{
	clock_t saved = ee_local_deadline;

	ee_rewrite4_run(chain, library, task);
	ee_resub_run(chain, library, task);

	ee_local_deadline = clock() + (clock_t)EE_DECOMPOSE_CHAIN_SECONDS * CLOCKS_PER_SEC;

	ee_rewrite_local_run(chain, task, ee_decompose_log, (void*)name, ee_parallel);
	ee_resub_run(chain, library, task);

	ee_local_deadline = saved;
}

static bool ee_decompose_chain(const Problem* problem, const Library* library, const Decomposition* dec, Netlist* chain)
{
	const Task* task  = &problem->task;
	clock_t     start = clock();
	u32         words = task->words;
	Task        part  = *task;

	if (!ee_decompose_merge(chain, task, dec, true))
		return false;

	part.targets = (u64*)calloc((size_t)task->output_bits * words, sizeof(u64));

	assert(part.targets != NULL);

	bool alive = true;

	for (u32 g = 0; g < dec->group_count && alive && !ee_dash_skipping(); g++)
	{
		const DecomposeGroup* group = &dec->groups[g];

		if (group->done)
		{
			for (u32 h = 0; h < group->count; h++)
				memcpy(part.targets + (size_t)group->outputs[h] * words, task->targets + (size_t)group->outputs[h] * words, words * sizeof(u64));

			continue;
		}

		for (u32 h = 0; h < group->count && alive && !ee_dash_skipping(); h++)
		{
			u32     y    = group->outputs[h];
			clock_t step = clock();

			memcpy(part.targets + (size_t)y * words, task->targets + (size_t)y * words, words * sizeof(u64));

			u32  total = part.output_bits * part.rows;
			bool done  = ee_net_score(chain, library, &part) == total;

			if (!done)
			{
				ee_decompose_chain_patch(chain, &part, problem->name, clock() + (clock_t)EE_DECOMPOSE_CHAIN_SECONDS * CLOCKS_PER_SEC, true);

				done = ee_net_score(chain, library, &part) == total;
			}

			const char* how = "patch";

			if (!done && library->count > 1)
			{
				done = ee_decompose_chain_evolve(chain, problem, library, &part, y, group->budget < EE_DECOMPOSE_CHAIN_BUDGET ? group->budget : EE_DECOMPOSE_CHAIN_BUDGET, true);
				how  = "modules";
			}

			if (!done)
			{
				done = ee_decompose_chain_evolve(chain, problem, library, &part, y, group->budget < EE_DECOMPOSE_CHAIN_BUDGET ? group->budget : EE_DECOMPOSE_CHAIN_BUDGET, false);
				how  = "gates";
			}

			u32 built = ee_net_cost(chain, library);

			if (done)
				ee_decompose_chain_compress(chain, library, &part, problem->name);

			done = done && ee_net_score(chain, library, &part) == total;

			printf("%s: chain output %u by %s: %s, %u -> %u " EE_COST_UNIT " after compression   (%.2f s)\n", problem->name, y, how, done ? "solved" : "FAILED", built, ee_net_cost(chain, library), (f64)(clock() - step) / CLOCKS_PER_SEC);
			ee_dash_event("%s: chain output %u by %s, %s, %u -> %u " EE_COST_UNIT, problem->name, y, how, done ? "solved" : "failed", built, ee_net_cost(chain, library));

			alive = done;
		}
	}

	free(part.targets);

	u32 total   = task->output_bits * task->rows;
	u32 correct = ee_net_score(chain, library, task);

	printf("%s: chain over solved groups: %u " EE_COST_UNIT ", %s, %u wrong bits   (%.2f s)\n", problem->name, ee_net_cost(chain, library), correct == total ? "correct" : "WRONG", total - correct, (f64)(clock() - start) / CLOCKS_PER_SEC);
	ee_dash_event("%s: chain %u " EE_COST_UNIT ", %u wrong bits", problem->name, ee_net_cost(chain, library), total - correct);

	return true;
}

static bool ee_shannon_seed(const Problem* problem, const Library* library, Netlist* seed)
{
	const Task* task   = &problem->task;
	clock_t     start  = clock();
	u32         leaves = 0;
	u32         splits = 0;

	if (!EE_DECOMPOSE_SHANNON || !ee_task_full(task) || ee_dash_skipping())
		return false;

	if (!ee_shannon_build(seed, task, library, &leaves, &splits))
	{
		printf("%s: Shannon decomposition does not fit the netlist\n", problem->name);
		return false;
	}

	u32 built = ee_net_cost(seed, library);

	if (!ee_net_correct(seed, library, task))
	{
		printf("%s: Shannon circuit is wrong, discarded\n", problem->name);
		return false;
	}

	ee_decompose_chain_compress(seed, library, task, problem->name);

	printf("%s: Shannon circuit: %u splits, %u exact leaves, %u -> %u " EE_COST_UNIT " after compression, %s   (%.2f s)\n", problem->name, splits, leaves, built, ee_net_cost(seed, library), ee_net_correct(seed, library, task) ? "correct" : "WRONG", (f64)(clock() - start) / CLOCKS_PER_SEC);
	ee_dash_event("%s: Shannon circuit %u -> %u " EE_COST_UNIT, problem->name, built, ee_net_cost(seed, library));

	return ee_net_correct(seed, library, task);
}

static bool ee_decompose_solve(const Problem* problem, const Library* library, Netlist* seed)
{
	static Decomposition dec;

	const Task* task = &problem->task;

	if (EE_DECOMPOSE == 0)
		return false;

	if (!ee_task_full(task))
	{
		printf("%s: decomposition skipped, no full truth table\n", problem->name);
		return false;
	}

	ee_decompose_plan(&dec, task);
	ee_decompose_print(&dec, problem->name);
	ee_dash_round(problem->name, 0);

	if (!dec.useful && EE_DECOMPOSE == 1 && ee_shannon_seed(problem, library, seed))
		return true;

	if (!dec.useful && EE_DECOMPOSE == 1)
	{
		ee_dash_event("%s: decomposition not useful, %u groups, largest support %u of %u", problem->name, dec.group_count, dec.largest, dec.inputs);
		return false;
	}

	clock_t start = clock();

	ee_dash_event("%s: decomposition into %u groups, largest support %u of %u", problem->name, dec.group_count, dec.largest, dec.inputs);

	for (u32 g = 0; g < dec.group_count && !ee_dash_skipping(); g++)
	{
		DecomposeGroup* group = &dec.groups[g];

		if (group->kind == EE_GROUP_EVOLVE)
			continue;

		Task sub = ee_decompose_task(task, group);

		group->net = (Netlist*)malloc(sizeof(Netlist));

		assert(group->net != NULL);

		if (group->kind == EE_GROUP_TRIVIAL)
		{
			ee_decompose_trivial(group, &sub);

			group->done = true;

			ee_decompose_report(problem, library, group, g, "trivial");
		}
		else if (ee_decompose_exact_timed(group, &sub, library))
		{
			group->done = true;

			ee_decompose_report(problem, library, group, g, "exact SAT");
		}

		ee_task_free(&sub);
	}

	static Netlist chain;

	bool chained = false;
	u32  open    = 0;

	bool wide = false;

	for (u32 g = 0; g < dec.group_count; g++)
	{
		open += !dec.groups[g].done;
		wide  = wide || (!dec.groups[g].done && EE_SAMPLE_FROM_BITS > 0 && dec.groups[g].size >= EE_SAMPLE_FROM_BITS);
	}

	if (wide && EE_DECOMPOSE_CHAIN)
		printf("%s: output chain skipped, a group has %u or more inputs and evolves on a row sample\n", problem->name, (u32)EE_SAMPLE_FROM_BITS);

	if (EE_DECOMPOSE_CHAIN && open > 0 && !wide && !ee_dash_skipping())
		chained = ee_decompose_chain(problem, library, &dec, &chain);

	if (chained && ee_net_score(&chain, library, task) == task->output_bits * task->rows)
	{
		static Netlist cut;

		*seed = chain;

		if (ee_shannon_seed(problem, library, &cut) && ee_net_cost(&cut, library) < ee_net_cost(seed, library))
		{
			printf("%s: Shannon circuit is cheaper than the chain and becomes the seed\n", problem->name);

			*seed = cut;
		}

		ee_decompose_free(&dec);

		return true;
	}

	for (u32 g = 0; g < dec.group_count && !ee_dash_skipping(); g++)
	{
		DecomposeGroup* group = &dec.groups[g];

		if (group->done)
			continue;

		Task sub = ee_decompose_task(task, group);

		if (group->net == NULL)
			group->net = (Netlist*)malloc(sizeof(Netlist));

		assert(group->net != NULL);

		ee_decompose_stage(problem, library, group, &sub, g);
		ee_decompose_report(problem, library, group, g, "evolution");

		ee_task_free(&sub);
	}

	bool merged = ee_decompose_merge(seed, task, &dec, false);

	if (chained && (!merged || ee_net_score(&chain, library, task) > ee_net_score(seed, library, task) || (ee_net_score(&chain, library, task) == ee_net_score(seed, library, task) && ee_net_cost(&chain, library) < ee_net_cost(seed, library))))
	{
		printf("%s: chain circuit is better than the merged groups and becomes the seed\n", problem->name);

		*seed  = chain;
		merged = true;
	}

	static Netlist cut;

	if (ee_shannon_seed(problem, library, &cut) && (!merged || ee_net_score(seed, library, task) < task->output_bits * task->rows || ee_net_cost(&cut, library) < ee_net_cost(seed, library)))
	{
		printf("%s: Shannon circuit becomes the seed\n", problem->name);

		*seed  = cut;
		merged = true;
	}

	ee_decompose_free(&dec);

	if (!merged)
	{
		printf("%s: decomposition merge failed\n", problem->name);
		ee_dash_event("%s: decomposition merge failed", problem->name);
		return false;
	}

	u32 total   = task->output_bits * task->rows;
	u32 correct = ee_net_score(seed, library, task);
	u32 sum     = 0;

	for (u32 g = 0; g < dec.group_count; g++)
		sum += dec.groups[g].cost;

	printf("%s: merged circuit %u " EE_COST_UNIT " (sum of groups %u), %u nodes, %s, %u wrong bits   (%.2f s)\n", problem->name, ee_net_cost(seed, library), sum, seed->node_count, correct == total ? "correct" : "WRONG", total - correct, (f64)(clock() - start) / CLOCKS_PER_SEC);
	ee_dash_event("%s: merged seed %u " EE_COST_UNIT ", %s, %u wrong bits", problem->name, ee_net_cost(seed, library), correct == total ? "correct" : "wrong", total - correct);

	return true;
}

static u32 ee_seed_pool(const char* paths, const Library* library, const Task* task, Netlist* pool)
{
	char     list[4096];
	Netlist* trial = (Netlist*)malloc(sizeof(Netlist));
	u32      count = 0;

	assert(trial != NULL && strlen(paths) < sizeof(list));

	strcpy_s(list, sizeof(list), paths);

	char* next = NULL;

	for (char* path = strtok_s(list, ";", &next); path != NULL && count < EE_RUNS; path = strtok_s(NULL, ";", &next))
	{
		if (!ee_net_load_dump(trial, path, library) || !ee_net_fits(trial, task))
		{
			printf("seed %s: cannot load or does not fit\n", path);
			continue;
		}

		if (count > 0 && (!ee_net_correct(trial, library, task) || ee_net_flat(trial) != ee_net_flat(&pool[0])))
			continue;

		bool twin = false;

		for (u32 i = 0; i < count && !twin; i++)
			twin = ee_net_same(trial, &pool[i]);

		if (!twin)
			pool[count++] = *trial;
	}

	for (u32 i = 2; i < count; i++)
		for (u32 j = i; j > 1 && ee_net_cost(&pool[j], library) < ee_net_cost(&pool[j - 1], library); j--)
		{
			*trial      = pool[j];
			pool[j]     = pool[j - 1];
			pool[j - 1] = *trial;
		}

	free(trial);

	return count;
}

typedef struct Driver
{
	volatile LONG finished;
	Library       library;
	const char*   seed_path;
} Driver;

static DWORD WINAPI ee_driver(LPVOID parameter)
{
	Driver* driver = (Driver*)parameter;

	Problem add1 = ee_adder_problem("add1", 1, ee_truth_add1);
	Problem add2 = ee_adder_problem("add2", 2, ee_truth_add2);
	Problem add4 = ee_adder_problem("add4", 4, ee_truth_add4);
	Problem mul2 = ee_multiplier_problem("mul2", 2, ee_truth_mul2);
	Problem mul3 = ee_multiplier_problem("mul3", 3, ee_truth_mul3);
	Problem mul4 = ee_multiplier_problem("mul4", 4, ee_truth_mul4);
	Problem div2 = ee_divider_problem("div2", 2, ee_truth_div2);
	Problem div3 = ee_divider_problem("div3", 3, ee_truth_div3);
	Problem mux2 = ee_select_problem("mux2", 2, 1, 1, select_inputs, ee_truth_mux2);
	Problem mux4 = ee_select_problem("mux4", 4, 2, 1, select_inputs, ee_truth_mux4);
	Problem shl4 = ee_select_problem("shl4", 4, 2, 4, shifter_inputs, ee_truth_shl4);
	Problem shr4 = ee_select_problem("shr4", 4, 2, 4, shifter_inputs, ee_truth_shr4);
	Problem rol4 = ee_select_problem("rol4", 4, 2, 4, shifter_inputs, ee_truth_rol4);
	Problem add3 = ee_adder_problem("add3", 3, ee_truth_add3);
	Problem pop2 = ee_count_problem("pop2", 2);
	Problem pop4 = ee_count_problem("pop4", 4);
	Problem pop8 = ee_count_problem("pop8", 8);
	Problem sqr4 = ee_square_problem("sqr4", 4, ee_truth_sqr4);
	Problem isq8 = ee_root_problem("isqrt8", 8, ee_truth_isqrt8);
	Problem sn85 = ee_compare_problem("sn7485", ee_truth_7485);
	Problem cmp2 = ee_magnitude_problem("cmp2", 2, ee_truth_cmp2);
	Problem cmp3 = ee_magnitude_problem("cmp3", 3, ee_truth_cmp3);
	Problem cmp4 = ee_magnitude_problem("cmp4", 4, ee_truth_cmp4);
	Problem s181 = ee_alu_problem("sn74181", ee_truth_74181);
	Problem sub1 = ee_subtractor_problem("sub1", 1, ee_truth_sub1);
	Problem sub2 = ee_subtractor_problem("sub2", 2, ee_truth_sub2);
	Problem sub3 = ee_subtractor_problem("sub3", 3, ee_truth_sub3);
	Problem sub4 = ee_subtractor_problem("sub4", 4, ee_truth_sub4);
	Problem ror4 = ee_select_problem("ror4", 4, 2, 4, shifter_inputs, ee_truth_ror4);

	add1.minimum = EE_COST_AIG ? 7 : 9;
	mul2.minimum = EE_COST_AIG ? 8 : 13;
	div2.minimum = EE_COST_AIG ? 11 : 15;
	sub1.minimum = EE_COST_AIG ? 7 : 0;
	pop2.minimum = EE_COST_AIG ? 3 : 0;
	mux2.minimum = EE_COST_AIG ? 3 : 0;
	mux4.minimum = EE_COST_AIG ? 9 : 0;

	ee_alu_reference(&ee_alu_net);

	s181.reference = &ee_alu_net;
	s181.sampled   = true;

	Library* library = &driver->library;

	if (EE_LOCAL_SAT)
		ee_cache_load(EE_LOCAL_CACHE_PATH);

	Netlist* seeds      = (Netlist*)calloc(EE_RUNS, sizeof(Netlist));
	Netlist* block_nets = (Netlist*)calloc(EE_RUNS, sizeof(Netlist));
	Netlist* flat_nets  = (Netlist*)calloc(EE_RUNS, sizeof(Netlist));

	assert(seeds      != NULL);
	assert(block_nets != NULL);
	assert(flat_nets  != NULL);

	Problem* sequence[] = { &mul4 };
	Problem* known[]    = { &add1, &add2, &add3, &add4, &mul2, &mul3, &mul4, &div2, &div3, &mux2, &mux4, &shl4, &shr4, &rol4, &ror4, &pop2, &pop4, &pop8, &sqr4, &isq8, &sn85, &cmp2, &cmp3, &cmp4, &s181, &sub1, &sub2, &sub3, &sub4 };
	char     variable[32];
	DWORD    length     = GetEnvironmentVariableA("EE_TASK", variable, sizeof(variable));
	char*    chosen     = length > 0 && length < sizeof(variable) ? variable : NULL;

	for (u32 i = 0; chosen != NULL && i < sizeof(known) / sizeof(known[0]); i++)
		if (strcmp(chosen, known[i]->name) == 0)
			sequence[0] = known[i];

	if (chosen != NULL && strcmp(chosen, sequence[0]->name) != 0)
		printf("EE_TASK=%s is not a built-in problem, running %s\n", chosen, sequence[0]->name);

	printf("task %s, salt %u\n", sequence[0]->name, ee_salt);

	if (EE_LOCAL_SAT && EE_REWRITE4)
	{
		clock_t table_start = clock();
		FILE*   table       = NULL;

		fopen_s(&table, EE_REWRITE_PATH, "rb");

		if (table != NULL)
			fclose(table);
		else
			printf("%s is missing, building the NPN table before the first stage\n", EE_REWRITE_PATH);

		bool ready = ee_rewrite_init();

		printf("NPN table %s   (%.2f s)\n", ready ? "ready" : "NOT ready", (f64)(clock() - table_start) / CLOCKS_PER_SEC);
	}

	bool        textbook  = false;
	const Task* first     = &sequence[0]->task;
	u32         pooled    = driver->seed_path != NULL ? ee_seed_pool(driver->seed_path, library, first, seeds) : 0;
	bool        from_file = pooled > 0;

	if (driver->seed_path != NULL && !from_file)
		printf("seed %s: cannot load or does not fit %s\n", driver->seed_path, sequence[0]->name);

	if (from_file)
	{
		u32 best_runs = pooled == 1 ? EE_RUNS : (u32)(EE_SEED_BEST_SHARE * EE_RUNS);

		for (u32 run = EE_RUNS; run-- > 0;)
		{
			seeds[run]         = run < best_runs ? seeds[0] : seeds[1 + (run - best_runs) % (pooled - 1)];
			ee_seed_valid[run] = true;
		}

		printf("seed %s: %u distinct circuits, best in %u runs: %u / %u bits, %u " EE_COST_UNIT "\n", driver->seed_path, pooled, best_runs, ee_net_score(&seeds[0], library, first), first->output_bits * first->rows, ee_net_cost(&seeds[0], library));

		for (u32 run = best_runs; run < EE_RUNS && run < best_runs + pooled - 1; run++)
			printf("  seed for run %u: %u " EE_COST_UNIT "\n", run, ee_net_cost(&seeds[run], library));
		ee_dash_event("seed from file in all runs: %u of %u bits wrong, %u " EE_COST_UNIT, first->output_bits * first->rows - ee_net_score(&seeds[0], library, first), first->output_bits * first->rows, ee_net_cost(&seeds[0], library));
	}

	if (!from_file && EE_TEXTBOOK_RUNS > 0 && strncmp(sequence[0]->name, "mul", 3) == 0 && ee_seed_multiplier(&seeds[0], library, sequence[0]->task.input_widths[0]))
		textbook = ee_net_correct(&seeds[0], library, &sequence[0]->task);

	if (textbook)
	{
		for (u32 run = 0; run < EE_RUNS; run++)
		{
			seeds[run]         = seeds[0];
			ee_seed_valid[run] = run < EE_TEXTBOOK_RUNS;
		}

		printf("textbook %s seeds %u runs: %u blocks, %u " EE_COST_UNIT "\n", sequence[0]->name, EE_TEXTBOOK_RUNS, seeds[0].node_count, ee_net_cost(&seeds[0], library));
		ee_dash_event("textbook %s in %u runs: %u blocks, %u " EE_COST_UNIT, sequence[0]->name, EE_TEXTBOOK_RUNS, seeds[0].node_count, ee_net_cost(&seeds[0], library));
	}

	for (u32 p = 0; p < sizeof(sequence) / sizeof(sequence[0]); p++)
	{
		ee_task_best_cost = UINT32_MAX;
		ee_module_gain    = true;

		ee_fanout_reset();
		ee_dash_skip_clear();

		if (EE_FANOUT_SEEDED && !EE_FANOUT_EVENT && p == 0 && (textbook || from_file) && ee_solution(sequence[p], library, &seeds[0]))
		{
			ee_fan.best = ee_net_cost(&seeds[0], library);
			ee_fan.tau  = EE_FANOUT_ROUNDS > 0 ? EE_FANOUT_ROUNDS - 1 : 0;

			printf("seeded start at %u " EE_COST_UNIT ": fan-out armed after the first round without gain\n", ee_fan.best);
			ee_dash_event("seeded start at %u " EE_COST_UNIT ": fan-out after the first round without gain", ee_fan.best);
		}

		ee_seed_flat = false;

		if (!(p == 0 && (textbook || from_file)) && ee_decompose_solve(sequence[p], library, &seeds[0]))
		{
			bool merged_ok = ee_net_correct(&seeds[0], library, &sequence[p]->task);

			for (u32 run = 0; run < EE_RUNS; run++)
			{
				seeds[run]         = seeds[0];
				ee_seed_valid[run] = (merged_ok && !EE_DECOMPOSE_HALF) || !EE_DECOMPOSE_SPREAD || run % 2 == 0;
			}

			if (EE_DECOMPOSE_SPREAD && (!merged_ok || EE_DECOMPOSE_HALF))
				printf("%s: merged seed is %s, it seeds half of the runs, the other half start from scratch\n", sequence[p]->name, merged_ok ? "correct" : "wrong");

			ee_seed_flat = true;
		}

		ee_dash_skip_clear();

		if (sequence[p]->reference == NULL && EE_SAMPLE_FROM_BITS > 0 && sequence[p]->task.input_bits >= EE_SAMPLE_FROM_BITS && sequence[p]->task.rows == 1u << sequence[p]->task.input_bits)
		{
			ee_table_keep(&sequence[p]->task);

			sequence[p]->sampled = true;
		}

		if (sequence[p]->sampled || sequence[p]->task.input_bits > EE_TASK_MAX_BITS)
		{
			ee_sample_open(&ee_sample, &sequence[p]->task, sequence[p]->reference, library, EE_OMEGA_START, EE_OMEGA_LIMIT, ee_seed(0, p, 0x5A3E));

			printf("%s: sampled mode, %u input bits, %u rows in the sample, reference %u " EE_COST_UNIT "\n", sequence[p]->name, sequence[p]->task.input_bits, sequence[p]->task.rows, sequence[p]->reference != NULL ? ee_net_cost(sequence[p]->reference, library) : 0);
			ee_dash_event("%s: sampled mode, %u rows, reference %u " EE_COST_UNIT, sequence[p]->name, sequence[p]->task.rows, sequence[p]->reference != NULL ? ee_net_cost(sequence[p]->reference, library) : 0);
		}

		for (u32 round = 1; round <= EE_ROUNDS; round++)
		{
			char path[128];

			ee_run_round(round, sequence[p], library, seeds, round > 1 || ee_seed_flat || (p == 0 && (textbook || from_file)), block_nets, flat_nets);

			snprintf(path, sizeof(path), "assets/library/%s.lib", sequence[p]->name);

			if (ee_library_save(library, path))
				ee_dash_event("library saved to %s (%u modules)", path, library->count - 1);

			if (ee_dash_skipping() || (sequence[p]->minimum > 0 && ee_task_best_cost <= sequence[p]->minimum))
			{
				printf("%s: %s after round %u\n", sequence[p]->name, ee_dash_skipping() ? "skipped" : "known minimum reached", round);
				ee_dash_event("%s: %s after round %u", sequence[p]->name, ee_dash_skipping() ? "skipped" : "known minimum reached", round);
				break;
			}
		}

		if (EE_SAVE_SOLUTION && ee_task_best_cost != UINT32_MAX && library->count < EE_MAX_MODULES && sequence[p]->task.input_bits <= EE_MAX_MODULE_BITS)
		{
			char path[128];
			u32  index = ee_library_add(library, &ee_task_best);
			s32  same  = ee_library_find_same(library, &library->modules[index]);

			if (same >= 0)
			{
				free(library->modules[index].truth);

				library->modules[index].truth = NULL;
				library->count--;

				ee_dash_event("%s solution (%u " EE_COST_UNIT ") already in library as %s", sequence[p]->name, ee_task_best_cost, library->modules[same].name);
			}
			else
			{
				Module* module = &library->modules[index];

				for (u32 c = 0; c + 1 < EE_NAME_LENGTH && sequence[p]->name[c] != 0; c++)
					module->name[c] = (char)(sequence[p]->name[c] >= 'a' && sequence[p]->name[c] <= 'z' ? sequence[p]->name[c] - 32 : sequence[p]->name[c]);

				module->name[strlen(sequence[p]->name) < EE_NAME_LENGTH ? strlen(sequence[p]->name) : EE_NAME_LENGTH - 1] = 0;
				module->pinned = true;

				printf("solution saved as module %s: %u " EE_COST_UNIT "\n", module->name, module->cost);
				ee_dash_event("solution saved as module %s: %u " EE_COST_UNIT, module->name, module->cost);
			}

			snprintf(path, sizeof(path), "assets/library/%s.lib", sequence[p]->name);
			ee_library_save(library, path);
		}
		else if (EE_SAVE_SOLUTION && ee_task_best_cost != UINT32_MAX && library->count >= EE_MAX_MODULES)
		{
			printf("solution not saved: library is full (%u modules)\n", library->count);
			ee_dash_event("%s solution (%u " EE_COST_UNIT ") not saved: library is full", sequence[p]->name, ee_task_best_cost);
		}

		if (ee_sampling(sequence[p]))
		{
			printf("%s: %u counterexamples in total, final sample %u rows\n", sequence[p]->name, ee_sample.found, ee_sample.count);
			ee_dash_event("%s: %u counterexamples in total, final sample %u rows", sequence[p]->name, ee_sample.found, ee_sample.count);

			ee_sample_close(&ee_sample);
		}
	}

	const Problem* last = sequence[sizeof(sequence) / sizeof(sequence[0]) - 1];

	if (ee_best_valid)
		ee_dash_final(library, &ee_best_net, last->input_names, last->output_names, ee_best_title);

	ee_dash_stage(EE_STAGE_DONE);
	ee_dash_event("all rounds finished");

	free(seeds);
	free(block_nets);
	free(flat_nets);
	ee_library_free(library);
	ee_task_free(&add1.task);
	ee_task_free(&add2.task);
	ee_task_free(&add4.task);
	ee_task_free(&mul2.task);
	ee_task_free(&mul3.task);
	ee_task_free(&mul4.task);
	ee_task_free(&div2.task);
	ee_task_free(&div3.task);

	InterlockedExchange(&driver->finished, 1);

	return 0;
}

int main(int argc, char** argv)
{
	static Driver driver;

	setvbuf(stdout, NULL, _IONBF, 0);

	bool automatic = argc > 1 && strcmp(argv[1], "auto") == 0;
	char salt[16];
	DWORD salt_length = GetEnvironmentVariableA("EE_SALT", salt, sizeof(salt));

	if (salt_length > 0 && salt_length < sizeof(salt))
		ee_salt = (u32)strtoul(salt, NULL, 10);

	CreateDirectoryA("assets/trace", NULL);
	CreateDirectoryA("assets/library", NULL);

	ee_trace_index = _fsopen("assets/trace/index.txt", "w", _SH_DENYWR);

	ee_dash_init(EE_ROUNDS);
	ee_dash_open();
	if (EE_WIRES)
	{
		static Library wires;

		wires = ee_library_new();

		ee_library_add_wires(&wires);
		ee_library_save(&wires, "assets/library/wires.lib");
		ee_library_free(&wires);

		wires = ee_library_new();

		ee_library_add_gates(&wires);
		ee_library_save(&wires, "assets/library/gates.lib");
		ee_library_free(&wires);
	}

	ee_pick_scan("assets/library");

	for (u32 f = 0; EE_WIRES && f < ee_picker.file_count; f++)
		for (u32 i = 1; (strcmp(ee_picker.files[f].title, "wires.lib") == 0 || strcmp(ee_picker.files[f].title, "gates.lib") == 0) && i < ee_picker.files[f].library.count; i++)
			ee_picker.files[f].take[i] = true;

	bool start = automatic;

	while (!start && !WindowShouldClose())
		start = ee_pick_frame();

	if (!start)
	{
		ee_dash_close();

		return 0;
	}

	for (u32 f = 0; automatic && argc > 2 && f < ee_picker.file_count; f++)
	{
		PickFile* file = &ee_picker.files[f];

		if (strcmp(file->title, argv[2]) != 0)
			continue;

		for (u32 i = 1; i < file->library.count; i++)
			file->take[i] = true;
	}

	driver.library   = ee_pick_library();
	driver.seed_path = automatic && argc > 3 ? argv[3] : NULL;

	ee_crash_install();
	ee_profile_start();

	HANDLE thread = CreateThread(NULL, 8u << 20, ee_driver, &driver, 0, NULL);

	assert(thread != NULL);

	while (!WindowShouldClose() && !(automatic && driver.finished))
		ee_dash_frame();

	ee_dash_close();

	if (ee_trace_index != NULL)
		fflush(ee_trace_index);

	if (driver.finished)
	{
		WaitForSingleObject(thread, INFINITE);
		CloseHandle(thread);

		if (ee_trace_index != NULL)
			fclose(ee_trace_index);
	}

	ee_profile_report("assets/profile.txt");

	return 0;
}
