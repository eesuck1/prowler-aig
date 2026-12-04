#ifndef EE_REWRITE_H
#define EE_REWRITE_H

#include "ee_mine.h"
#include "ee_local.h"

#ifndef EE_REWRITE4
#define EE_REWRITE4          (1)
#endif
#define EE_REWRITE_CLASSES   (222)
#define EE_REWRITE_GATES     (20)
#define EE_REWRITE_SEARCH    (12)
#define EE_REWRITE_CUTS      (8)
#define EE_REWRITE_MERGED    ((EE_REWRITE_CUTS + 1) * (EE_REWRITE_CUTS + 1))
#define EE_REWRITE_PASSES    (16)
#define EE_REWRITE_SLOTS     (4096)
#define EE_REWRITE_SIGNALS   (EE_LOCAL_CAPACITY + 64 + 1)
#define EE_REWRITE_BUDGET    (300000)
#define EE_REWRITE_THREADS   (4)
#define EE_REWRITE_EXHAUST   (20)
#define EE_REWRITE_RANDOM    (1024)
#define EE_REWRITE_MAGIC     (0x344E504Eu)
#define EE_REWRITE_PATH      "assets/npn4.bin"

_Static_assert(EE_REWRITE_SLOTS >= 2 * EE_LOCAL_CAPACITY, "EE_REWRITE_SLOTS must hold twice the AIG capacity");

typedef struct RewriteClass
{
	u16 truth;
	u8  gates;
	u8  out;
	u8  exact;
	u8  fan[EE_REWRITE_GATES][2];
} RewriteClass;

typedef struct RewriteMap
{
	u8 cls;
	u8 perm;
	u8 neg;
	u8 out;
} RewriteMap;

typedef struct RewriteTable
{
	RewriteClass  classes[EE_REWRITE_CLASSES];
	RewriteMap    map[1u << 16];
	u8            perms[24][4];
	u32           count;
	bool          generated;
	bool          ready;
	volatile LONG next;
} RewriteTable;

typedef struct RewriteCut
{
	u32 leaves[4];
	u32 size;
	u32 truth;
} RewriteCut;

typedef struct Rewriter
{
	LocalAig   trial;
	LocalAig   temp;
	RewriteCut cuts[EE_REWRITE_SIGNALS][EE_REWRITE_CUTS + 1];
	u32        cut_count[EE_REWRITE_SIGNALS];
	u32        refs[EE_REWRITE_SIGNALS];
	u32        leaf[EE_REWRITE_SIGNALS];
	u32        freed[EE_REWRITE_SIGNALS];
	u32        seen[EE_REWRITE_SIGNALS];
	u32        value[EE_REWRITE_SIGNALS];
	u32        map[EE_REWRITE_SIGNALS];
	u32        slots[EE_REWRITE_SLOTS];
	u32        scratch[EE_REWRITE_SLOTS];
	u32        mark;
} Rewriter;

static RewriteTable ee_rewrite_table;
static INIT_ONCE    ee_rewrite_once = INIT_ONCE_STATIC_INIT;

static const u32 ee_rewrite_vars[4] = { 0xAAAAu, 0xCCCCu, 0xF0F0u, 0xFF00u };

static u32 ee_rewrite_transform(u32 truth, const u8* perm, u32 neg, u32 out)
{
	u32 result = 0;

	for (u32 x = 0; x < 16; x++)
	{
		u32 y = 0;

		for (u32 j = 0; j < 4; j++)
			y |= (((x >> perm[j]) ^ (neg >> j)) & 1u) << j;

		result |= (((truth >> y) ^ out) & 1u) << x;
	}

	return result;
}

static u32 ee_rewrite_class_truth(const RewriteClass* entry)
{
	u32 value[5 + EE_REWRITE_GATES] = { 0 };

	for (u32 j = 0; j < 4; j++)
		value[1 + j] = ee_rewrite_vars[j];

	for (u32 i = 0; i < entry->gates; i++)
	{
		u32 a = entry->fan[i][0];
		u32 b = entry->fan[i][1];

		assert((a >> 1) < 5 + i && (b >> 1) < 5 + i);

		value[5 + i] = (value[a >> 1] ^ ((a & 1u) ? 0xFFFFu : 0)) & (value[b >> 1] ^ ((b & 1u) ? 0xFFFFu : 0));
	}

	assert((u32)(entry->out >> 1) < 5u + entry->gates);

	return (value[entry->out >> 1] ^ ((entry->out & 1u) ? 0xFFFFu : 0)) & 0xFFFFu;
}

static void ee_rewrite_perms(void)
{
	u32 count = 0;

	for (u32 a = 0; a < 4; a++)
		for (u32 b = 0; b < 4; b++)
			for (u32 c = 0; c < 4; c++)
				for (u32 d = 0; d < 4; d++)
				{
					if (a == b || a == c || a == d || b == c || b == d || c == d)
						continue;

					ee_rewrite_table.perms[count][0] = (u8)a;
					ee_rewrite_table.perms[count][1] = (u8)b;
					ee_rewrite_table.perms[count][2] = (u8)c;
					ee_rewrite_table.perms[count][3] = (u8)d;
					count++;
				}

	assert(count == 24);
}

static void ee_rewrite_map_build(void)
{
	RewriteTable* table = &ee_rewrite_table;

	memset(table->map, 0xFF, sizeof(table->map));

	table->count = 0;

	for (u32 f = 0; f < (1u << 16); f++)
	{
		if (table->map[f].cls != 0xFF)
			continue;

		assert(table->count < EE_REWRITE_CLASSES);

		table->classes[table->count].truth = (u16)f;

		for (u32 p = 0; p < 24; p++)
			for (u32 neg = 0; neg < 16; neg++)
				for (u32 out = 0; out < 2; out++)
				{
					u32 g = ee_rewrite_transform(f, table->perms[p], neg, out);

					if (table->map[g].cls != 0xFF)
						continue;

					table->map[g].cls  = (u8)table->count;
					table->map[g].perm = (u8)p;
					table->map[g].neg  = (u8)neg;
					table->map[g].out  = (u8)out;
				}

		table->count++;
	}

	assert(table->count == EE_REWRITE_CLASSES);
}

static bool ee_rewrite_map_check(void)
{
	const RewriteTable* table = &ee_rewrite_table;

	for (u32 f = 0; f < (1u << 16); f++)
	{
		const RewriteMap* map = &table->map[f];

		if (map->cls >= table->count || map->perm >= 24 || map->neg >= 16 || map->out >= 2)
			return false;

		if (ee_rewrite_transform(table->classes[map->cls].truth, table->perms[map->perm], map->neg, map->out) != f)
			return false;
	}

	return true;
}

static bool ee_rewrite_class_check(const RewriteClass* entry, u16 truth)
{
	if (entry->truth != truth || entry->gates > EE_REWRITE_GATES || (u32)(entry->out >> 1) >= 5u + entry->gates)
		return false;

	for (u32 i = 0; i < entry->gates; i++)
		if ((u32)(entry->fan[i][0] >> 1) >= 5 + i || (u32)(entry->fan[i][1] >> 1) >= 5 + i)
			return false;

	return ee_rewrite_class_truth(entry) == truth;
}

static u32 ee_rewrite_option_truth(u32 option)
{
	u32 j;
	u32 l;
	u32 p;
	u32 q;

	ee_local_option_parts(option, &j, &l, &p, &q);

	assert(l < 4);

	return (ee_rewrite_vars[j] ^ (p ? 0xFFFFu : 0)) & (ee_rewrite_vars[l] ^ (q ? 0xFFFFu : 0));
}

static bool ee_rewrite_orbit_least(u32 truth, u32 option)
{
	u32 g = ee_rewrite_option_truth(option);

	for (u32 p = 0; p < 24; p++)
	{
		for (u32 neg = 0; neg < 16; neg++)
		{
			u32 image = ee_rewrite_transform(truth, ee_rewrite_table.perms[p], neg, 0);

			if (image != truth && image != (truth ^ 0xFFFFu))
				continue;

			u32 moved = ee_rewrite_transform(g, ee_rewrite_table.perms[p], neg, 0);

			for (u32 other = 0; other < option; other++)
				if (ee_rewrite_option_truth(other) == moved)
					return false;
		}
	}

	return true;
}

static void ee_rewrite_flush(SatSolver* solver, Clauses* clauses)
{
	ee_sat_reserve(solver, clauses->vars);

	for (u32 c = 0, start = 0; c < clauses->count; c++)
	{
		if (clauses->items[c] != 0)
			continue;

		ee_sat_add(solver, clauses->items + start, c - start);
		start = c + 1;
	}

	clauses->count = 0;
}

static s32 ee_rewrite_exact(RewriteClass* entry, u32 k, u64 budget)
{
	SatSolver* solver  = (SatSolver*)malloc(sizeof(SatSolver));
	Clauses    clauses = { 0 };
	s32*       choose[EE_REWRITE_SEARCH];
	u32        options[EE_REWRITE_SEARCH];
	s32        x[EE_REWRITE_SEARCH][16];
	s32        w       = 0;
	u32        truth   = entry->truth;

	assert(solver != NULL && k >= 1 && k <= EE_REWRITE_SEARCH);

	for (u32 i = 0; i < k; i++)
	{
		options[i] = 2 * (4 + i) * (3 + i);
		choose[i]  = (s32*)malloc(options[i] * sizeof(s32));

		assert(choose[i] != NULL);

		for (u32 o = 0; o < options[i]; o++)
			choose[i][o] = ee_clauses_var(&clauses);

		ee_clauses_exactly_one(&clauses, choose[i], options[i]);

		for (u32 t = 0; t < 16; t++)
			x[i][t] = ee_clauses_var(&clauses);
	}

	w = ee_clauses_var(&clauses);

	for (u32 o = 0; o < options[0]; o++)
		if (!ee_rewrite_orbit_least(truth, o))
			ee_clauses_add(&clauses, (s32[]){ -choose[0][o] }, 1);

	for (u32 i = 0; i < k; i++)
	{
		for (u32 t = 0; t < 16; t++)
		{
			s32 g = x[i][t];
			u32 o = 0;

			for (u32 l = 1; l < 4 + i; l++)
			{
				for (u32 j = 0; j < l; j++)
				{
					for (u32 pq = 0; pq < 4; pq++, o++)
					{
						u32 p  = pq >> 1;
						u32 q  = pq & 1u;
						s32 c  = choose[i][o];
						s32 la = j < 4 ? 0 : (p ? -x[j - 4][t] : x[j - 4][t]);
						s32 lb = l < 4 ? 0 : (q ? -x[l - 4][t] : x[l - 4][t]);
						u32 va = j < 4 ? ((ee_rewrite_vars[j] >> t) & 1u) ^ p : 2;
						u32 vb = l < 4 ? ((ee_rewrite_vars[l] >> t) & 1u) ^ q : 2;

						if (va == 0 || vb == 0)
						{
							ee_clauses_two(&clauses, -c, -g);
							continue;
						}

						s32 lits[4] = { -c, g, 0, 0 };
						u32 count   = 2;

						if (la != 0)
						{
							ee_clauses_add(&clauses, (s32[]){ -c, -g, la }, 3);
							lits[count++] = -la;
						}

						if (lb != 0)
						{
							ee_clauses_add(&clauses, (s32[]){ -c, -g, lb }, 3);
							lits[count++] = -lb;
						}

						ee_clauses_add(&clauses, lits, count);
					}
				}
			}

			assert(o == options[i]);
		}
	}

	for (u32 t = 0; t < 16; t++)
	{
		s32 g = x[k - 1][t];

		if ((truth >> t) & 1u)
		{
			ee_clauses_two(&clauses, g, w);
			ee_clauses_two(&clauses, -g, -w);
		}
		else
		{
			ee_clauses_two(&clauses, -g, w);
			ee_clauses_two(&clauses, g, -w);
		}
	}

	for (u32 i = 0; i + 1 < k; i++)
	{
		for (u32 later = i + 1; later < k; later++)
			for (u32 j = 0; j < 4 + i; j++)
				for (u32 pq = 0; pq < 4; pq++)
					ee_clauses_push(&clauses, choose[later][ee_local_option(j, 4 + i, pq >> 1, pq & 1u)]);

		for (u32 later = i + 1; later < k; later++)
			for (u32 l = 4 + i + 1; l < 4 + later; l++)
				for (u32 pq = 0; pq < 4; pq++)
					ee_clauses_push(&clauses, choose[later][ee_local_option(4 + i, l, pq >> 1, pq & 1u)]);

		ee_clauses_push(&clauses, 0);
	}

	for (u32 i = 0; i + 1 < k; i++)
	{
		s32 previous = 0;

		for (u32 o = 0; o < options[i]; o++)
		{
			s32 above = ee_clauses_var(&clauses);

			ee_clauses_two(&clauses, -choose[i][o], above);
			ee_clauses_two(&clauses, -choose[i + 1][o], -above);

			if (previous != 0)
				ee_clauses_two(&clauses, -above, previous);

			previous = above;
		}
	}

	for (u32 i = 0; i < k; i++)
	{
		for (u32 f = 0; f < 10; f++)
		{
			u32 column = f < 8 ? ee_rewrite_vars[f >> 1] ^ ((f & 1u) ? 0xFFFFu : 0) : (f == 8 ? 0 : 0xFFFFu);

			for (u32 t = 0; t < 16; t++)
				ee_clauses_push(&clauses, ((column >> t) & 1u) ? -x[i][t] : x[i][t]);

			ee_clauses_push(&clauses, 0);
		}

		for (u32 i2 = i + 1; i2 < k; i2++)
		{
			for (u32 same = 0; same < 2; same++)
			{
				s32 aux[16];

				for (u32 t = 0; t < 16; t++)
				{
					aux[t] = ee_clauses_var(&clauses);

					ee_clauses_add(&clauses, (s32[]){ -aux[t], x[i][t], same ? -x[i2][t] : x[i2][t] }, 3);
					ee_clauses_add(&clauses, (s32[]){ -aux[t], -x[i][t], same ? x[i2][t] : -x[i2][t] }, 3);
				}

				ee_clauses_add(&clauses, aux, 16);
			}
		}
	}

	ee_sat_init(solver, clauses.vars);
	ee_rewrite_flush(solver, &clauses);

	s32 result = ee_sat_solve(solver, budget);

	if (result == 1)
	{
		for (u32 i = 0; i < k; i++)
		{
			for (u32 o = 0; o < options[i]; o++)
			{
				if (!ee_sat_model(solver, (u32)choose[i][o]))
					continue;

				u32 j;
				u32 l;
				u32 p;
				u32 q;

				ee_local_option_parts(o, &j, &l, &p, &q);

				entry->fan[i][0] = (u8)ee_local_lit(j < 4 ? 1 + j : 5 + (j - 4), p);
				entry->fan[i][1] = (u8)ee_local_lit(l < 4 ? 1 + l : 5 + (l - 4), q);
				break;
			}
		}

		entry->gates = (u8)k;
		entry->out   = (u8)ee_local_lit(5 + k - 1, ee_sat_model(solver, (u32)w));
	}

	ee_sat_free(solver);
	free(solver);
	free(clauses.items);

	for (u32 i = 0; i < k; i++)
		free(choose[i]);

	return result;
}

static void ee_rewrite_synth(RewriteClass* entry, u64 budget)
{
	u32 limit = entry->gates < EE_REWRITE_SEARCH ? entry->gates : EE_REWRITE_SEARCH + 1;

	entry->exact = 1;

	if (entry->truth == 0 || entry->truth == 0xFFFFu)
	{
		entry->gates = 0;
		entry->out   = (u8)(entry->truth & 1u);
		return;
	}

	for (u32 j = 0; j < 4; j++)
	{
		if (entry->truth == ee_rewrite_vars[j] || entry->truth == (ee_rewrite_vars[j] ^ 0xFFFFu))
		{
			entry->gates = 0;
			entry->out   = (u8)ee_local_lit(1 + j, entry->truth != ee_rewrite_vars[j]);
			return;
		}
	}

	for (u32 k = 1; k < limit; k++)
	{
		s32 result = ee_rewrite_exact(entry, k, budget);

		if (result < 0)
			entry->exact = 0;

		if (result != 1)
			continue;

		assert(ee_rewrite_class_check(entry, entry->truth));

		return;
	}

}

static DWORD WINAPI ee_rewrite_worker(LPVOID parameter)
{
	RewriteTable* table = (RewriteTable*)parameter;

	for (;;)
	{
		LONG index = InterlockedIncrement(&table->next) - 1;

		if (index >= (LONG)table->count)
			return 0;

		ee_rewrite_synth(&table->classes[index], EE_REWRITE_BUDGET);
	}
}

static u32 ee_rewrite_emit(RewriteClass* entry, u32 truth, const u32* inputs)
{
	const RewriteMap*   map  = &ee_rewrite_table.map[truth];
	const RewriteClass* from = &ee_rewrite_table.classes[map->cls];
	const u8*           perm = ee_rewrite_table.perms[map->perm];
	u32                 lits[5 + EE_REWRITE_GATES];

	assert(from->gates <= EE_REWRITE_SEARCH);

	lits[0] = 0;

	for (u32 j = 0; j < 4; j++)
		lits[1 + j] = inputs[perm[j]] ^ ((map->neg >> j) & 1u);

	for (u32 i = 0; i < from->gates; i++)
	{
		assert(entry->gates < EE_REWRITE_GATES);

		entry->fan[entry->gates][0] = (u8)(lits[from->fan[i][0] >> 1] ^ (from->fan[i][0] & 1u));
		entry->fan[entry->gates][1] = (u8)(lits[from->fan[i][1] >> 1] ^ (from->fan[i][1] & 1u));
		lits[5 + i]                 = ee_local_lit(5 + entry->gates, 0);
		entry->gates               += 1;
	}

	return lits[from->out >> 1] ^ (from->out & 1u) ^ map->out;
}

static void ee_rewrite_shannon(RewriteClass* entry)
{
	u32 inputs[4] = { ee_local_lit(1, 0), ee_local_lit(2, 0), ee_local_lit(3, 0), ee_local_lit(4, 0) };
	u32 high      = (u32)(entry->truth >> 8) & 0xFFu;
	u32 low       = (u32)entry->truth & 0xFFu;

	entry->gates = 0;
	entry->exact = 0;

	u32 one  = ee_rewrite_emit(entry, high | (high << 8), inputs);
	u32 zero = ee_rewrite_emit(entry, low | (low << 8), inputs);

	assert(entry->gates + 3 <= EE_REWRITE_GATES);

	entry->fan[entry->gates][0]     = (u8)inputs[3];
	entry->fan[entry->gates][1]     = (u8)one;
	entry->fan[entry->gates + 1][0] = (u8)(inputs[3] ^ 1u);
	entry->fan[entry->gates + 1][1] = (u8)zero;
	entry->fan[entry->gates + 2][0] = (u8)ee_local_lit(5 + entry->gates, 1);
	entry->fan[entry->gates + 2][1] = (u8)ee_local_lit(6 + entry->gates, 1);
	entry->out                      = (u8)ee_local_lit(7 + entry->gates, 1);
	entry->gates                   += 3;

	assert(ee_rewrite_class_check(entry, entry->truth));
}

static void ee_rewrite_generate(void)
{
	RewriteTable* table = &ee_rewrite_table;

	for (u32 c = 0; c < table->count; c++)
		table->classes[c].gates = EE_REWRITE_SEARCH + 1;

	HANDLE threads[EE_REWRITE_THREADS];

	table->next = 0;

	for (u32 t = 0; t < EE_REWRITE_THREADS; t++)
		threads[t] = CreateThread(NULL, 4u << 20, ee_rewrite_worker, table, 0, NULL);

	for (u32 t = 0; t < EE_REWRITE_THREADS; t++)
		assert(threads[t] != NULL);

	WaitForMultipleObjects(EE_REWRITE_THREADS, threads, TRUE, INFINITE);

	for (u32 t = 0; t < EE_REWRITE_THREADS; t++)
		CloseHandle(threads[t]);

	for (u32 c = 0; c < table->count; c++)
		if (table->classes[c].gates > EE_REWRITE_SEARCH)
			ee_rewrite_shannon(&table->classes[c]);

	table->generated = true;
}

static bool ee_rewrite_load(const char* path)
{
	RewriteTable* table = &ee_rewrite_table;
	RewriteClass* read  = (RewriteClass*)malloc(sizeof(table->classes));
	FILE*         file  = NULL;
	u32           head[3];
	bool          ok    = false;

	assert(read != NULL);

	fopen_s(&file, path, "rb");

	if (file != NULL)
	{
		ok = fread(head, sizeof(u32), 3, file) == 3 && head[0] == EE_REWRITE_MAGIC && head[1] == (u32)sizeof(RewriteClass) && head[2] == table->count;
		ok = ok && fread(read, sizeof(RewriteClass), table->count, file) == table->count;

		fclose(file);
	}

	for (u32 c = 0; c < table->count && ok; c++)
		ok = ee_rewrite_class_check(&read[c], table->classes[c].truth);

	if (ok)
		memcpy(table->classes, read, table->count * sizeof(RewriteClass));

	free(read);

	return ok;
}

static void ee_rewrite_save(const char* path)
{
	const RewriteTable* table = &ee_rewrite_table;
	FILE*               file  = NULL;
	u32                 head[3] = { EE_REWRITE_MAGIC, (u32)sizeof(RewriteClass), table->count };

	fopen_s(&file, path, "wb");

	if (file == NULL)
		return;

	fwrite(head, sizeof(u32), 3, file);
	fwrite(table->classes, sizeof(RewriteClass), table->count, file);
	fclose(file);
}

static BOOL CALLBACK ee_rewrite_init_once(PINIT_ONCE once, PVOID parameter, PVOID* context)
{
	RewriteTable* table = &ee_rewrite_table;

	(void)once;
	(void)parameter;
	(void)context;

	ee_rewrite_perms();
	ee_rewrite_map_build();

	bool mapped = ee_rewrite_map_check();

	assert(mapped);

	if (!ee_rewrite_load(EE_REWRITE_PATH))
	{
		ee_rewrite_generate();
		ee_rewrite_save(EE_REWRITE_PATH);
	}

	bool built = mapped;

	for (u32 c = 0; c < table->count && built; c++)
		built = ee_rewrite_class_check(&table->classes[c], table->classes[c].truth);

	assert(built);

	table->ready = built;

	return TRUE;
}

static bool ee_rewrite_init(void)
{
	InitOnceExecuteOnce(&ee_rewrite_once, ee_rewrite_init_once, NULL, NULL);

	return ee_rewrite_table.ready;
}

static u32 ee_rewrite_trivial(u32 a, u32 b)
{
	u32 lo = a < b ? a : b;
	u32 hi = a < b ? b : a;

	if (lo == 0)
		return 0;

	if (lo == 1)
		return hi;

	if (lo == hi)
		return lo;

	if (lo == (hi ^ 1u))
		return 0;

	return ~0u;
}

static u32 ee_rewrite_slot(u32 a, u32 b)
{
	u32 h = a * 0x9E3779B1u + b;

	h ^= h >> 15;
	h *= 0x85EBCA77u;
	h ^= h >> 13;

	return h & (EE_REWRITE_SLOTS - 1);
}

static u32 ee_rewrite_find(const u32* slots, const LocalAig* aig, u32 a, u32 b)
{
	u32 lo = a < b ? a : b;
	u32 hi = a < b ? b : a;

	for (u32 s = ee_rewrite_slot(lo, hi); slots[s] != 0; s = (s + 1) & (EE_REWRITE_SLOTS - 1))
	{
		u32 i = slots[s] - 1;

		if (aig->fan[i][0] == lo && aig->fan[i][1] == hi)
			return ee_local_lit(1 + aig->inputs + i, 0);
	}

	return ~0u;
}

static void ee_rewrite_insert(u32* slots, const LocalAig* aig, u32 i)
{
	u32 s = ee_rewrite_slot(aig->fan[i][0], aig->fan[i][1]);

	assert(aig->fan[i][0] < aig->fan[i][1]);

	while (slots[s] != 0)
		s = (s + 1) & (EE_REWRITE_SLOTS - 1);

	slots[s] = i + 1;
}

static u32 ee_rewrite_and(LocalAig* aig, u32* slots, u32 a, u32 b)
{
	u32 lit = ee_rewrite_trivial(a, b);

	if (lit != ~0u)
		return lit;

	lit = ee_rewrite_find(slots, aig, a, b);

	if (lit != ~0u)
		return lit;

	assert(aig->count < EE_LOCAL_CAPACITY);

	aig->fan[aig->count][0] = a < b ? a : b;
	aig->fan[aig->count][1] = a < b ? b : a;

	ee_rewrite_insert(slots, aig, aig->count);

	return ee_local_lit(1 + aig->inputs + aig->count++, 0);
}

static void ee_rewrite_copy(LocalAig* to, const LocalAig* from)
{
	to->inputs       = from->inputs;
	to->count        = from->count;
	to->output_count = from->output_count;

	memcpy(to->fan, from->fan, (size_t)from->count * sizeof(from->fan[0]));
	memcpy(to->outputs, from->outputs, (size_t)from->output_count * sizeof(u32));
}

static bool ee_rewrite_strash(LocalAig* aig, LocalAig* temp, u32* slots, u32* map)
{
	if (!ee_local_compact(aig))
		return false;

	u32 n = aig->inputs;

	temp->inputs       = n;
	temp->count        = 0;
	temp->output_count = aig->output_count;

	memset(slots, 0, EE_REWRITE_SLOTS * sizeof(u32));

	for (u32 s = 0; s <= n; s++)
		map[s] = ee_local_lit(s, 0);

	for (u32 i = 0; i < aig->count; i++)
	{
		u32 a = map[aig->fan[i][0] >> 1] ^ (aig->fan[i][0] & 1u);
		u32 b = map[aig->fan[i][1] >> 1] ^ (aig->fan[i][1] & 1u);

		map[n + 1 + i] = ee_rewrite_and(temp, slots, a, b);
	}

	for (u32 j = 0; j < aig->output_count; j++)
		temp->outputs[j] = map[aig->outputs[j] >> 1] ^ (aig->outputs[j] & 1u);

	if (!ee_local_compact(temp))
		return false;

	ee_rewrite_copy(aig, temp);

	return true;
}

static void ee_rewrite_merge(const RewriteCut* a, const RewriteCut* b, RewriteCut* out, bool* fits)
{
	u32 i = 0;
	u32 j = 0;

	out->size = 0;
	*fits     = true;

	while (i < a->size || j < b->size)
	{
		u32 next = j >= b->size || (i < a->size && a->leaves[i] < b->leaves[j]) ? a->leaves[i] : b->leaves[j];

		if (out->size == 4)
		{
			*fits = false;
			return;
		}

		out->leaves[out->size++] = next;

		i += i < a->size && a->leaves[i] == next;
		j += j < b->size && b->leaves[j] == next;
	}
}

static bool ee_rewrite_subset(const RewriteCut* inner, const RewriteCut* outer)
{
	if (inner->size > outer->size)
		return false;

	for (u32 i = 0, j = 0; i < inner->size; i++)
	{
		while (j < outer->size && outer->leaves[j] < inner->leaves[i])
			j++;

		if (j == outer->size || outer->leaves[j] != inner->leaves[i])
			return false;
	}

	return true;
}

static u32 ee_rewrite_eval(Rewriter* rw, const LocalAig* aig, u32 signal)
{
	if (rw->seen[signal] == rw->mark)
		return rw->value[signal];

	assert(signal > aig->inputs);

	u32 i  = signal - aig->inputs - 1;
	u32 fa = aig->fan[i][0];
	u32 fb = aig->fan[i][1];
	u32 a  = ee_rewrite_eval(rw, aig, fa >> 1) ^ ((fa & 1u) ? 0xFFFFu : 0);
	u32 b  = ee_rewrite_eval(rw, aig, fb >> 1) ^ ((fb & 1u) ? 0xFFFFu : 0);

	rw->seen[signal]  = rw->mark;
	rw->value[signal] = a & b & 0xFFFFu;

	return rw->value[signal];
}

static u32 ee_rewrite_cut_truth(Rewriter* rw, const LocalAig* aig, u32 signal, const RewriteCut* cut)
{
	rw->mark++;

	for (u32 j = 0; j < cut->size; j++)
	{
		rw->seen[cut->leaves[j]]  = rw->mark;
		rw->value[cut->leaves[j]] = ee_rewrite_vars[j];
	}

	return ee_rewrite_eval(rw, aig, signal);
}

static void ee_rewrite_node_cuts(Rewriter* rw, const LocalAig* aig, u32 signal)
{
	RewriteCut list[EE_REWRITE_MERGED];
	u32        count = 0;
	u32        i     = signal - aig->inputs - 1;
	u32        a     = aig->fan[i][0] >> 1;
	u32        b     = aig->fan[i][1] >> 1;

	assert(a > 0 && b > 0 && a < signal && b < signal);

	for (u32 x = 0; x < rw->cut_count[a]; x++)
	{
		for (u32 y = 0; y < rw->cut_count[b]; y++)
		{
			RewriteCut cut;
			bool       fits;
			bool       dominated = false;

			ee_rewrite_merge(&rw->cuts[a][x], &rw->cuts[b][y], &cut, &fits);

			if (!fits)
				continue;

			for (u32 c = 0; c < count && !dominated; c++)
				dominated = ee_rewrite_subset(&list[c], &cut);

			if (dominated)
				continue;

			u32 kept = 0;

			for (u32 c = 0; c < count; c++)
				if (!ee_rewrite_subset(&cut, &list[c]))
					list[kept++] = list[c];

			count         = kept;
			list[count++] = cut;
		}
	}

	for (u32 c = 1; c < count; c++)
	{
		RewriteCut item = list[c];
		u32        d    = c;

		while (d > 0 && list[d - 1].size > item.size)
		{
			list[d] = list[d - 1];
			d--;
		}

		list[d] = item;
	}

	RewriteCut* cuts = rw->cuts[signal];

	cuts[0].size      = 1;
	cuts[0].leaves[0] = signal;
	cuts[0].truth     = ee_rewrite_vars[0];

	rw->cut_count[signal] = 1;

	for (u32 c = 0; c < count && rw->cut_count[signal] <= EE_REWRITE_CUTS; c++)
	{
		cuts[rw->cut_count[signal]]       = list[c];
		cuts[rw->cut_count[signal]].truth = ee_rewrite_cut_truth(rw, aig, signal, &list[c]);
		rw->cut_count[signal]            += 1;
	}
}

static void ee_rewrite_prepare(Rewriter* rw, const LocalAig* aig)
{
	u32 n = aig->inputs;

	assert(1 + n + aig->count <= EE_REWRITE_SIGNALS);

	memset(rw->slots, 0, sizeof(rw->slots));
	memset(rw->refs, 0, (1 + n + aig->count) * sizeof(u32));

	for (u32 i = 0; i < aig->count; i++)
	{
		ee_rewrite_insert(rw->slots, aig, i);

		rw->refs[aig->fan[i][0] >> 1] += 1;
		rw->refs[aig->fan[i][1] >> 1] += 1;
	}

	for (u32 j = 0; j < aig->output_count; j++)
		rw->refs[aig->outputs[j] >> 1] += 1;

	rw->cut_count[0] = 0;

	for (u32 s = 1; s <= n; s++)
	{
		rw->cuts[s][0].size      = 1;
		rw->cuts[s][0].leaves[0] = s;
		rw->cuts[s][0].truth     = ee_rewrite_vars[0];
		rw->cut_count[s]         = 1;
	}

	for (u32 i = 0; i < aig->count; i++)
		ee_rewrite_node_cuts(rw, aig, n + 1 + i);
}

static u32 ee_rewrite_deref(Rewriter* rw, const LocalAig* aig, u32 signal)
{
	u32 count = 1;
	u32 i     = signal - aig->inputs - 1;

	rw->freed[signal] = rw->mark;

	for (u32 k = 0; k < 2; k++)
	{
		u32 child = aig->fan[i][k] >> 1;

		if (rw->leaf[child] == rw->mark)
			continue;

		assert(child > aig->inputs && rw->refs[child] > 0);

		rw->refs[child] -= 1;

		if (rw->refs[child] == 0)
			count += ee_rewrite_deref(rw, aig, child);
	}

	return count;
}

static void ee_rewrite_reref(Rewriter* rw, const LocalAig* aig, u32 signal)
{
	u32 i = signal - aig->inputs - 1;

	for (u32 k = 0; k < 2; k++)
	{
		u32 child = aig->fan[i][k] >> 1;

		if (rw->leaf[child] == rw->mark)
			continue;

		if (rw->refs[child] == 0)
			ee_rewrite_reref(rw, aig, child);

		rw->refs[child] += 1;
	}
}

static void ee_rewrite_inputs(const RewriteCut* cut, u32* lits)
{
	const RewriteMap* map  = &ee_rewrite_table.map[cut->truth];
	const u8*         perm = ee_rewrite_table.perms[map->perm];

	lits[0] = 0;

	for (u32 j = 0; j < 4; j++)
		lits[1 + j] = (perm[j] < cut->size ? ee_local_lit(cut->leaves[perm[j]], 0) : 0) ^ ((map->neg >> j) & 1u);
}

static s32 ee_rewrite_gain(Rewriter* rw, const LocalAig* aig, u32 signal, const RewriteCut* cut)
{
	const RewriteMap*   map   = &ee_rewrite_table.map[cut->truth];
	const RewriteClass* entry = &ee_rewrite_table.classes[map->cls];
	u32                 lits[5 + EE_REWRITE_GATES];
	u8                  fresh[5 + EE_REWRITE_GATES] = { 0 };
	u32                 added = 0;
	bool                loop  = false;

	rw->mark++;

	for (u32 j = 0; j < cut->size; j++)
		rw->leaf[cut->leaves[j]] = rw->mark;

	u32 freed = ee_rewrite_deref(rw, aig, signal);

	ee_rewrite_inputs(cut, lits);

	for (u32 i = 0; i < entry->gates; i++)
	{
		u32 fa  = entry->fan[i][0];
		u32 fb  = entry->fan[i][1];
		u32 lit = ~0u;

		if (!fresh[fa >> 1] && !fresh[fb >> 1])
		{
			u32 a = lits[fa >> 1] ^ (fa & 1u);
			u32 b = lits[fb >> 1] ^ (fb & 1u);

			lit = ee_rewrite_trivial(a, b);
			lit = lit != ~0u ? lit : ee_rewrite_find(rw->slots, aig, a, b);
		}

		if (lit == ~0u)
		{
			fresh[5 + i]  = 1;
			lits[5 + i]   = 0;
			added        += 1;
			continue;
		}

		u32 found = lit >> 1;

		loop = loop || found == signal;

		if (found > aig->inputs && rw->freed[found] == rw->mark)
		{
			rw->freed[found]  = 0;
			added            += 1;
		}

		lits[5 + i] = lit;
	}

	u32 root = entry->out >> 1;

	loop = loop || (!fresh[root] && (lits[root] >> 1) == signal);

	ee_rewrite_reref(rw, aig, signal);

	return loop ? 0 : (s32)freed - (s32)added;
}

static bool ee_rewrite_try(Rewriter* rw, LocalAig* aig, u32 signal, const RewriteCut* cut, u32 cost)
{
	const RewriteMap*   map   = &ee_rewrite_table.map[cut->truth];
	const RewriteClass* entry = &ee_rewrite_table.classes[map->cls];
	LocalAig*           trial = &rw->trial;
	u32                 base  = aig->count;
	u32                 lits[5 + EE_REWRITE_GATES];

	if (base + entry->gates > EE_LOCAL_CAPACITY)
		return false;

	ee_rewrite_copy(trial, aig);
	ee_rewrite_inputs(cut, lits);

	for (u32 i = 0; i < entry->gates; i++)
	{
		u32 a   = lits[entry->fan[i][0] >> 1] ^ (entry->fan[i][0] & 1u);
		u32 b   = lits[entry->fan[i][1] >> 1] ^ (entry->fan[i][1] & 1u);
		u32 lit = ee_rewrite_trivial(a, b);

		lit = lit != ~0u ? lit : ee_rewrite_find(rw->slots, aig, a, b);

		if (lit == ~0u)
		{
			trial->fan[trial->count][0] = a < b ? a : b;
			trial->fan[trial->count][1] = a < b ? b : a;

			lit = ee_local_lit(1 + trial->inputs + trial->count++, 0);
		}

		if ((lit >> 1) == signal)
			return false;

		lits[5 + i] = lit;
	}

	u32 root = lits[entry->out >> 1] ^ (entry->out & 1u) ^ map->out;

	if ((root >> 1) == signal)
		return false;

	for (u32 i = 0; i < base; i++)
		for (u32 k = 0; k < 2; k++)
			if ((trial->fan[i][k] >> 1) == signal)
				trial->fan[i][k] = root ^ (trial->fan[i][k] & 1u);

	for (u32 j = 0; j < trial->output_count; j++)
		if ((trial->outputs[j] >> 1) == signal)
			trial->outputs[j] = root ^ (trial->outputs[j] & 1u);

	if (!ee_rewrite_strash(trial, &rw->temp, rw->scratch, rw->map) || trial->count >= cost)
		return false;

	ee_rewrite_copy(aig, trial);

	return true;
}

static bool ee_rewrite_node(Rewriter* rw, LocalAig* aig, u32 signal)
{
	s32 gains[EE_REWRITE_CUTS + 1];
	u32 order[EE_REWRITE_CUTS + 1];
	u32 count = 0;

	for (u32 c = 1; c < rw->cut_count[signal]; c++)
	{
		s32 gain = ee_rewrite_gain(rw, aig, signal, &rw->cuts[signal][c]);

		if (gain <= 0)
			continue;

		u32 d = count++;

		while (d > 0 && gains[d - 1] < gain)
		{
			gains[d] = gains[d - 1];
			order[d] = order[d - 1];
			d--;
		}

		gains[d] = gain;
		order[d] = c;
	}

	for (u32 c = 0; c < count; c++)
	{
		RewriteCut cut = rw->cuts[signal][order[c]];

		if (ee_rewrite_try(rw, aig, signal, &cut, aig->count))
			return true;
	}

	return false;
}

static u32 ee_rewrite_aig(LocalAig* aig, u32* replaced)
{
	Rewriter* rw = (Rewriter*)calloc(1, sizeof(Rewriter));

	assert(rw != NULL);

	*replaced = 0;

	u32 pass = ee_rewrite_strash(aig, &rw->temp, rw->scratch, rw->map) ? 0 : EE_REWRITE_PASSES;

	for (; pass < EE_REWRITE_PASSES; pass++)
	{
		u32 accepted = 0;

		ee_rewrite_prepare(rw, aig);

		for (u32 i = 0; i < aig->count; i++)
		{
			if (!ee_rewrite_node(rw, aig, aig->inputs + 1 + i))
				continue;

			accepted += 1;

			ee_rewrite_prepare(rw, aig);
		}

		*replaced += accepted;

		if (accepted == 0)
			break;
	}

	free(rw);

	return pass;
}

static u64 ee_rewrite_low(u32 b)
{
	static const u64 low[6] = { 0xAAAAAAAAAAAAAAAAull, 0xCCCCCCCCCCCCCCCCull, 0xF0F0F0F0F0F0F0F0ull, 0xFF00FF00FF00FF00ull, 0xFFFF0000FFFF0000ull, 0xFFFFFFFF00000000ull };

	return low[b];
}

static void ee_rewrite_simulate(const LocalAig* aig, const u64* inputs, u64* value, u64* outputs)
{
	value[0] = 0;

	memcpy(value + 1, inputs, aig->inputs * sizeof(u64));

	for (u32 i = 0; i < aig->count; i++)
	{
		u32 a = aig->fan[i][0];
		u32 b = aig->fan[i][1];

		value[1 + aig->inputs + i] = (value[a >> 1] ^ ((a & 1u) ? ~0ull : 0)) & (value[b >> 1] ^ ((b & 1u) ? ~0ull : 0));
	}

	for (u32 j = 0; j < aig->output_count; j++)
		outputs[j] = value[aig->outputs[j] >> 1] ^ ((aig->outputs[j] & 1u) ? ~0ull : 0);
}

static bool ee_rewrite_same(const LocalAig* a, const LocalAig* b)
{
	if (a->inputs != b->inputs || a->output_count != b->output_count)
		return false;

	u32  n      = a->inputs;
	bool full   = n <= EE_REWRITE_EXHAUST;
	u64  chunks = full ? (n <= 6 ? 1ull : 1ull << (n - 6)) : EE_REWRITE_RANDOM;
	u64* value  = (u64*)malloc(EE_REWRITE_SIGNALS * sizeof(u64));
	u64  rng    = 0x9E3779B97F4A7C15ull;
	bool same   = true;

	assert(value != NULL && 1 + n + a->count <= EE_REWRITE_SIGNALS && 1 + n + b->count <= EE_REWRITE_SIGNALS);

	for (u64 chunk = 0; chunk < chunks && same; chunk++)
	{
		u64 inputs[64];
		u64 out_a[EE_NET_MAX_OUTPUT_BITS];
		u64 out_b[EE_NET_MAX_OUTPUT_BITS];

		assert(n <= 64);

		for (u32 v = 0; v < n; v++)
		{
			rng ^= rng << 13;
			rng ^= rng >> 7;
			rng ^= rng << 17;

			inputs[v] = !full ? rng : v < 6 ? ee_rewrite_low(v) : ((chunk >> (v - 6)) & 1u) ? ~0ull : 0;
		}

		ee_rewrite_simulate(a, inputs, value, out_a);
		ee_rewrite_simulate(b, inputs, value, out_b);

		same = memcmp(out_a, out_b, a->output_count * sizeof(u64)) == 0;
	}

	free(value);

	return same;
}

static bool ee_rewrite_local(LocalAig* aig, LocalLog log, void* user)
{
	if (!EE_REWRITE4 || aig->inputs > 64 || !ee_rewrite_init())
		return false;

	LocalAig* original = (LocalAig*)malloc(sizeof(LocalAig));
	LocalAig* result   = (LocalAig*)malloc(sizeof(LocalAig));
	clock_t   start    = clock();

	assert(original != NULL && result != NULL);

	if (!ee_local_compact(aig))
	{
		free(original);
		free(result);
		return false;
	}

	ee_rewrite_copy(original, aig);
	ee_rewrite_copy(result, aig);

	u32  replaced = 0;
	u32  passes   = ee_rewrite_aig(result, &replaced);
	u32  before   = ee_local_cost(original);
	u32  after    = ee_local_cost(result);
	bool same     = ee_rewrite_same(original, result);

	assert(same);

	bool better = same && after < before;

	if (better)
		ee_rewrite_copy(aig, result);

	ee_local_say(log, user, "rewrite4: %u -> %u AND, %u replacements in %u passes, %.1f ms%s", before, better ? after : before, replaced, passes, 1000.0 * (f64)(clock() - start) / CLOCKS_PER_SEC, same ? "" : ", REJECTED: simulation mismatch");

	free(original);
	free(result);

	return better;
}

static bool ee_rewrite_net(Netlist* net, LocalLog log, void* user)
{
	if (!EE_REWRITE4 || !ee_net_flat(net))
		return false;

	LocalAig* aig = (LocalAig*)malloc(sizeof(LocalAig));

	assert(aig != NULL);

	ee_local_from_net(aig, net);

	bool better = ee_rewrite_local(aig, log, user);

	if (better)
		ee_local_to_net(net, aig);

	free(aig);

	return better;
}

static bool ee_rewrite_local_run(Netlist* net, const Task* task, LocalLog log, void* user, LocalParallel parallel)
{
	bool rewritten = ee_rewrite_net(net, log, user);
	bool optimized = ee_local_run(net, task, log, user, parallel);
	bool polished  = optimized && ee_rewrite_net(net, log, user);

	return rewritten || optimized || polished;
}

static bool ee_rewrite4_run(Netlist* net, const Library* library, const Task* task)
{
	Netlist* result = (Netlist*)malloc(sizeof(Netlist));

	assert(result != NULL);

	*result = *net;

	bool changed = ee_rewrite_net(result, NULL, NULL);
	bool better  = changed && ee_net_score(result, library, task) >= ee_net_score(net, library, task) && ee_net_cost(result, library) < ee_net_cost(net, library);

	if (better)
		*net = *result;

	free(result);

	return better;
}

#endif // EE_REWRITE_H
