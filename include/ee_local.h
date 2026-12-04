#ifndef EE_LOCAL_H
#define EE_LOCAL_H

#include "stdio.h"
#include "stdarg.h"
#include "time.h"
#include "windows.h"
#include "ee_nodes.h"
#include "ee_netlist.h"
#include "ee_library.h"
#include "ee_evolve.h"
#include "ee_sat.h"

#define EE_LOCAL_CAPACITY      (EE_NET_CAPACITY + 64)
#define EE_LOCAL_SIGNALS       (EE_LOCAL_CAPACITY + EE_TASK_MAX_BITS + 1)
#define EE_LOCAL_PATCH_K       (10)
#define EE_LOCAL_PATCH_SIGNALS (48)
#define EE_LOCAL_PATCH_SEED    (16)
#define EE_LOCAL_PATCH_STEP    (8)
#define EE_LOCAL_PATCH_WRONG   (64)
#ifndef EE_LOCAL_LEAVES
#define EE_LOCAL_LEAVES        (6)
#endif
#ifndef EE_LOCAL_NODES
#define EE_LOCAL_NODES         (8)
#endif
#ifndef EE_LOCAL_BUDGET_START
#define EE_LOCAL_BUDGET_START  (20000)
#endif
#define EE_LOCAL_BUDGET_GROW   (10)
#ifndef EE_LOCAL_PATCH_DOWN
#define EE_LOCAL_PATCH_DOWN    (1)
#endif
#define EE_LOCAL_PATCH_LOW     (4)
#define EE_LOCAL_BUDGET_MAX    (20000000)
#define EE_LOCAL_FREE          (5000)
#define EE_LOCAL_QUICK         (10000)
#define EE_LOCAL_DEEP          (100000)
#define EE_LOCAL_CANON_TRIES   (720)
#define EE_LOCAL_CANON_WIDE    (96)
#ifndef EE_LOCAL_WIDE_CUT
#define EE_LOCAL_WIDE_CUT      (4)
#endif
#define EE_LOCAL_WORDS         (EE_LOCAL_LEAVES > 6 ? 1 << (EE_LOCAL_LEAVES - 6) : 1)
#define EE_LOCAL_SECONDS       (30)
#define EE_LOCAL_CACHE_MAGIC   (0x32534545u)

_Static_assert(EE_LOCAL_LEAVES >= 2 && EE_LOCAL_LEAVES <= 8, "EE_LOCAL_LEAVES must be in 2..8");
_Static_assert(EE_LOCAL_NODES >= 3 && EE_LOCAL_NODES <= 16, "EE_LOCAL_NODES must be in 3..16");

typedef void (*LocalLog)(void* user, const char* text);
typedef void (*LocalJob)(void* context, u32 index);
typedef void (*LocalParallel)(u32 count, LocalJob job, void* context);

typedef struct LocalAig
{
	u32 inputs;
	u32 count;
	u32 fan[EE_LOCAL_CAPACITY][2];
	u32 output_count;
	u32 outputs[EE_NET_MAX_OUTPUT_BITS];
} LocalAig;

typedef struct LocalEntry
{
	u64 key;
	u32 budget;
	u8  found;
	u8  roots;
	u8  gates[4 * EE_LOCAL_NODES];
	u8  outs[2 * EE_LOCAL_NODES];
} LocalEntry;

typedef struct LocalCache
{
	SRWLOCK     lock;
	u32*        slots;
	u32         capacity;
	LocalEntry* entries;
	u32         count;
	u32         limit;
	u32         hits;
	u32         solved;
	bool        dirty;
} LocalCache;

static LocalCache ee_cache = { SRWLOCK_INIT };
static clock_t    ee_local_deadline;

static __declspec(thread) clock_t ee_local_own_deadline;
static bool                       ee_local_give_up = true;

static clock_t ee_local_until(void)
{
	return ee_local_own_deadline != 0 ? ee_local_own_deadline : ee_local_deadline;
}

#ifndef EE_LOCAL_ODC
#define EE_LOCAL_ODC         (2)
#endif

#ifndef EE_LOCAL_PATCH_GIVE_UP
#define EE_LOCAL_PATCH_GIVE_UP (1)
#endif

#ifndef EE_LOCAL_SPLIT_FROM
#define EE_LOCAL_SPLIT_FROM  (12)
#endif


#ifndef EE_PATCH_FLOOR
#define EE_PATCH_FLOOR       (1)
#endif
#define EE_LOCAL_FLOORS      (1024)
#define EE_LOCAL_NO_FAMILY   (~0ull)

typedef struct LocalFloor
{
	SRWLOCK lock;
	u32     count;
	u64     keys[EE_LOCAL_FLOORS];
	u8      start[EE_LOCAL_FLOORS];
	u8      stop[EE_LOCAL_FLOORS];
	u32     skipped;
} LocalFloor;

static LocalFloor ee_floor = { SRWLOCK_INIT };

static void ee_local_floor_clear(void)
{
	AcquireSRWLockExclusive(&ee_floor.lock);

	ee_floor.count   = 0;
	ee_floor.skipped = 0;

	ReleaseSRWLockExclusive(&ee_floor.lock);
}

static s32 ee_local_floor_slot(u64 key)
{
	for (u32 i = 0; i < ee_floor.count; i++)
		if (ee_floor.keys[i] == key)
			return (s32)i;

	return -1;
}

static void ee_local_floor_get(u64 key, u32* start, u32* stop)
{
	if (!EE_PATCH_FLOOR || key == EE_LOCAL_NO_FAMILY)
		return;

	AcquireSRWLockShared(&ee_floor.lock);

	s32 slot = ee_local_floor_slot(key);

	if (slot >= 0)
	{
		*start = ee_floor.start[slot] > *start ? ee_floor.start[slot] : *start;
		*stop  = ee_floor.stop[slot] < *stop ? ee_floor.stop[slot] : *stop;
	}

	ReleaseSRWLockShared(&ee_floor.lock);
}

static void ee_local_floor_note(u64 key, u32 size, s32 result)
{
	if (!EE_PATCH_FLOOR || key == EE_LOCAL_NO_FAMILY || result == 1)
		return;

	AcquireSRWLockExclusive(&ee_floor.lock);

	s32 slot = ee_local_floor_slot(key);

	if (slot < 0 && ee_floor.count < EE_LOCAL_FLOORS)
	{
		slot                 = (s32)ee_floor.count++;
		ee_floor.keys[slot]  = key;
		ee_floor.start[slot] = 0;
		ee_floor.stop[slot]  = UINT8_MAX;
	}

	if (slot >= 0 && result == 0 && size + 1 > ee_floor.start[slot])
		ee_floor.start[slot] = (u8)(size + 1);

	if (slot >= 0 && result < 0 && size < ee_floor.stop[slot])
		ee_floor.stop[slot] = (u8)size;

	ReleaseSRWLockExclusive(&ee_floor.lock);
}

static u64 ee_local_mix(u64 hash, u64 value)
{
	hash ^= value + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
	hash ^= hash >> 31;
	hash *= 0xBF58476D1CE4E5B9ull;
	hash ^= hash >> 29;

	return hash;
}

static s32 ee_cache_slot(const LocalCache* cache, u64 key)
{
	if (cache->capacity == 0)
		return -1;

	for (u32 i = (u32)key & (cache->capacity - 1);; i = (i + 1) & (cache->capacity - 1))
	{
		if (cache->slots[i] == 0)
			return -1;

		if (cache->entries[cache->slots[i] - 1].key == key)
			return (s32)(cache->slots[i] - 1);
	}
}

static void ee_cache_index(LocalCache* cache, u32 entry)
{
	for (u32 i = (u32)cache->entries[entry].key & (cache->capacity - 1);; i = (i + 1) & (cache->capacity - 1))
	{
		if (cache->slots[i] == 0)
		{
			cache->slots[i] = entry + 1;
			return;
		}
	}
}

static void ee_cache_insert(LocalCache* cache, const LocalEntry* entry)
{
	s32 known = ee_cache_slot(cache, entry->key);

	cache->dirty = true;

	if (known >= 0)
	{
		cache->entries[known] = *entry;
		return;
	}

	if (cache->count == cache->limit)
	{
		cache->limit   = cache->limit == 0 ? 4096 : 2 * cache->limit;
		cache->entries = (LocalEntry*)realloc(cache->entries, cache->limit * sizeof(LocalEntry));

		assert(cache->entries != NULL);
	}

	if (2 * (cache->count + 1) > cache->capacity)
	{
		cache->capacity = cache->capacity == 0 ? 8192 : 2 * cache->capacity;

		free(cache->slots);

		cache->slots = (u32*)calloc(cache->capacity, sizeof(u32));

		assert(cache->slots != NULL);

		for (u32 e = 0; e < cache->count; e++)
			ee_cache_index(cache, e);
	}

	cache->entries[cache->count] = *entry;

	ee_cache_index(cache, cache->count);

	cache->count += 1;
}

static bool ee_cache_get(u64 key, LocalEntry* entry)
{
	AcquireSRWLockShared(&ee_cache.lock);

	s32 index = ee_cache_slot(&ee_cache, key);

	if (index >= 0)
		*entry = ee_cache.entries[index];

	ReleaseSRWLockShared(&ee_cache.lock);

	return index >= 0;
}

static void ee_cache_put(const LocalEntry* entry)
{
	AcquireSRWLockExclusive(&ee_cache.lock);
	ee_cache_insert(&ee_cache, entry);
	ReleaseSRWLockExclusive(&ee_cache.lock);
}

static void ee_cache_load(const char* path)
{
	FILE* file = NULL;
	u32   head[3];

	fopen_s(&file, path, "rb");

	if (file == NULL)
		return;

	if (fread(head, sizeof(u32), 3, file) == 3 && head[0] == EE_LOCAL_CACHE_MAGIC && head[1] == (u32)sizeof(LocalEntry))
	{
		LocalEntry entry;

		AcquireSRWLockExclusive(&ee_cache.lock);

		for (u32 e = 0; e < head[2] && fread(&entry, sizeof(entry), 1, file) == 1; e++)
			ee_cache_insert(&ee_cache, &entry);

		ee_cache.dirty = false;

		ReleaseSRWLockExclusive(&ee_cache.lock);
	}

	fclose(file);
}

static void ee_cache_save(const char* path)
{
	AcquireSRWLockExclusive(&ee_cache.lock);

	FILE* file = NULL;

	if (ee_cache.dirty)
		fopen_s(&file, path, "wb");

	if (file != NULL)
	{
		u32 head[3] = { EE_LOCAL_CACHE_MAGIC, (u32)sizeof(LocalEntry), ee_cache.count };

		fwrite(head, sizeof(u32), 3, file);
		fwrite(ee_cache.entries, sizeof(LocalEntry), ee_cache.count, file);
		fclose(file);

		ee_cache.dirty = false;
	}

	ReleaseSRWLockExclusive(&ee_cache.lock);
}

typedef struct Clauses
{
	s32* items;
	u32  count;
	u32  capacity;
	u32  vars;
} Clauses;

static void ee_clauses_push(Clauses* clauses, s32 value)
{
	if (clauses->count == clauses->capacity)
	{
		clauses->capacity = clauses->capacity < 1024 ? 1024 : clauses->capacity * 2;
		clauses->items    = (s32*)realloc(clauses->items, clauses->capacity * sizeof(s32));

		assert(clauses->items != NULL);
	}

	clauses->items[clauses->count++] = value;
}

static void ee_clauses_add(Clauses* clauses, const s32* lits, u32 count)
{
	for (u32 i = 0; i < count; i++)
		ee_clauses_push(clauses, lits[i]);

	ee_clauses_push(clauses, 0);
}

static void ee_clauses_two(Clauses* clauses, s32 a, s32 b)
{
	s32 lits[2] = { a, b };

	ee_clauses_add(clauses, lits, 2);
}

static s32 ee_clauses_var(Clauses* clauses)
{
	return (s32)++clauses->vars;
}

static void ee_clauses_exactly_one(Clauses* clauses, const s32* lits, u32 count)
{
	ee_clauses_add(clauses, lits, count);

	if (count < 2)
		return;

	s32 previous = ee_clauses_var(clauses);

	ee_clauses_two(clauses, -lits[0], previous);

	for (u32 i = 1; i + 1 < count; i++)
	{
		s32 next = ee_clauses_var(clauses);

		ee_clauses_two(clauses, -lits[i], next);
		ee_clauses_two(clauses, -previous, next);
		ee_clauses_two(clauses, -lits[i], -previous);

		previous = next;
	}

	ee_clauses_two(clauses, -lits[count - 1], -previous);
}

static u32 ee_local_option(u32 j, u32 l, u32 p, u32 q)
{
	return ((l * (l - 1) / 2 + j) << 2) | (p << 1) | q;
}

static void ee_local_option_parts(u32 option, u32* j, u32* l, u32* p, u32* q)
{
	u32 pair = option >> 2;
	u32 high = 1;

	while ((high + 1) * high / 2 <= pair)
		high++;

	*l = high;
	*j = pair - high * (high - 1) / 2;
	*p = (option >> 1) & 1u;
	*q = option & 1u;
}

static u32 ee_local_bit(const u64* column, u32 t)
{
	return (u32)((column[t >> 6] >> (t & 63)) & 1u);
}

typedef struct LocalSynth
{
	SatSolver solver;
	Clauses   clauses;
	u32       m;
	u32       k;
	u32       target_count;
	u32       rows;
	u32       capacity;
	s32*      x;
	s32*      choose[16];
	u32       options[16];
	u32       out_options;
	s32*      out_vars;
	bool      split;
	s32*      left[16];
	s32*      right[16];
	s32       flip_left[16];
	s32       flip_right[16];
} LocalSynth;

static void ee_local_synth_flush(LocalSynth* synth)
{
	Clauses* clauses = &synth->clauses;

	ee_sat_reserve(&synth->solver, clauses->vars);

	for (u32 c = 0, start = 0; c < clauses->count; c++)
	{
		if (clauses->items[c] != 0)
			continue;

		ee_sat_add(&synth->solver, clauses->items + start, c - start);
		start = c + 1;
	}

	clauses->count = 0;
}

static void ee_local_split_open(LocalSynth* synth)
{
	Clauses* clauses = &synth->clauses;
	u32      m       = synth->m;
	u32      k       = synth->k;

	for (u32 i = 0; i < k; i++)
	{
		u32  signals = m + i;
		s32* left    = (s32*)malloc(signals * sizeof(s32));
		s32* right   = (s32*)malloc(signals * sizeof(s32));

		assert(left != NULL && right != NULL && signals >= 2);

		for (u32 j = 0; j < signals; j++)
		{
			left[j]  = ee_clauses_var(clauses);
			right[j] = ee_clauses_var(clauses);
		}

		synth->left[i]       = left;
		synth->right[i]      = right;
		synth->flip_left[i]  = ee_clauses_var(clauses);
		synth->flip_right[i] = ee_clauses_var(clauses);

		ee_clauses_exactly_one(clauses, left, signals);
		ee_clauses_exactly_one(clauses, right, signals);

		s32 unit = -right[0];

		ee_clauses_add(clauses, &unit, 1);

		unit = -left[signals - 1];

		ee_clauses_add(clauses, &unit, 1);

		s32 below = left[0];

		for (u32 l = 1; l < signals; l++)
		{
			ee_clauses_two(clauses, -right[l], below);

			if (l + 1 == signals)
				break;

			s32 next = ee_clauses_var(clauses);

			ee_clauses_two(clauses, -below, next);
			ee_clauses_two(clauses, -left[l], next);

			s32 clause[3] = { -next, below, left[l] };

			ee_clauses_add(clauses, clause, 3);

			below = next;
		}
	}

	for (u32 h = 0; h < synth->target_count; h++)
	{
		s32* vars = synth->out_vars + (size_t)h * synth->out_options;

		for (u32 o = 0; o < synth->out_options; o++)
			vars[o] = ee_clauses_var(clauses);

		ee_clauses_exactly_one(clauses, vars, synth->out_options);
	}

	for (u32 i = 0; i < k; i++)
	{
		for (u32 h = 0; h < synth->target_count; h++)
			for (u32 pol = 0; pol < 2; pol++)
				ee_clauses_push(clauses, synth->out_vars[(size_t)h * synth->out_options + 2 * (m + i) + pol]);

		for (u32 later = i + 1; later < k; later++)
		{
			ee_clauses_push(clauses, synth->left[later][m + i]);
			ee_clauses_push(clauses, synth->right[later][m + i]);
		}

		ee_clauses_push(clauses, 0);
	}

	ee_sat_init(&synth->solver, clauses->vars);

	synth->solver.deadline = ee_local_until();

	ee_local_synth_flush(synth);
}

static void ee_local_split_operand(Clauses* clauses, const s32* select, s32 flip, s32 value, const u64* base, u32 words, u32 t, u32 m, u32 signals, const s32* x)
{
	for (u32 j = 0; j < signals; j++)
	{
		s32 c = select[j];

		if (j < m)
		{
			s32 polar = ee_local_bit(base + (size_t)j * words, t) ? -flip : flip;
			s32 one[3] = { -c, -value, polar };
			s32 two[3] = { -c, value, -polar };

			ee_clauses_add(clauses, one, 3);
			ee_clauses_add(clauses, two, 3);
			continue;
		}

		s32 g      = x[j - m];
		s32 a[4]   = { -c, -value, g, flip };
		s32 b[4]   = { -c, -value, -g, -flip };
		s32 d[4]   = { -c, value, -g, flip };
		s32 e[4]   = { -c, value, g, -flip };

		ee_clauses_add(clauses, a, 4);
		ee_clauses_add(clauses, b, 4);
		ee_clauses_add(clauses, d, 4);
		ee_clauses_add(clauses, e, 4);
	}
}

static void ee_local_split_row(LocalSynth* synth, const u64* base, u32 words, u32 t, const s32* x)
{
	Clauses* clauses = &synth->clauses;
	u32      m       = synth->m;

	for (u32 i = 0; i < synth->k; i++)
	{
		s32 a = ee_clauses_var(clauses);
		s32 b = ee_clauses_var(clauses);
		s32 g = x[i];

		ee_local_split_operand(clauses, synth->left[i], synth->flip_left[i], a, base, words, t, m, m + i, x);
		ee_local_split_operand(clauses, synth->right[i], synth->flip_right[i], b, base, words, t, m, m + i, x);

		s32 all[3] = { g, -a, -b };

		ee_clauses_two(clauses, -g, a);
		ee_clauses_two(clauses, -g, b);
		ee_clauses_add(clauses, all, 3);
	}
}

static void ee_local_synth_open(LocalSynth* synth, u32 m, u32 k, u32 target_count)
{
	Clauses* clauses = &synth->clauses;

	assert(k <= 16);

	memset(synth, 0, sizeof(*synth));

	synth->m            = m;
	synth->k            = k;
	synth->target_count = target_count;
	synth->out_options  = 2 * (m + k);
	synth->out_vars     = (s32*)malloc((size_t)target_count * synth->out_options * sizeof(s32));
	synth->split        = m >= EE_LOCAL_SPLIT_FROM;

	assert(synth->out_vars != NULL);

	if (synth->split)
	{
		ee_local_split_open(synth);
		return;
	}

	for (u32 i = 0; i < k; i++)
	{
		u32  signals = m + i;
		u32  count   = 2 * signals * (signals - 1);
		s32* choose  = (s32*)malloc(count * sizeof(s32));

		assert(choose != NULL);

		synth->options[i] = count;
		synth->choose[i]  = choose;

		for (u32 o = 0; o < count; o++)
			choose[o] = ee_clauses_var(clauses);

		ee_clauses_exactly_one(clauses, choose, count);
	}

	for (u32 h = 0; h < target_count; h++)
	{
		s32* vars = synth->out_vars + (size_t)h * synth->out_options;

		for (u32 o = 0; o < synth->out_options; o++)
			vars[o] = ee_clauses_var(clauses);

		ee_clauses_exactly_one(clauses, vars, synth->out_options);
	}

	for (u32 i = 0; i < k; i++)
	{
		for (u32 h = 0; h < target_count; h++)
			for (u32 pol = 0; pol < 2; pol++)
				ee_clauses_push(clauses, synth->out_vars[(size_t)h * synth->out_options + 2 * (m + i) + pol]);

		for (u32 later = i + 1; later < k; later++)
			for (u32 j = 0; j < m + i; j++)
				for (u32 pq = 0; pq < 4; pq++)
					ee_clauses_push(clauses, synth->choose[later][ee_local_option(j, m + i, pq >> 1, pq & 1u)]);

		for (u32 later = i + 1; later < k; later++)
			for (u32 l = m + i + 1; l < m + later; l++)
				for (u32 pq = 0; pq < 4; pq++)
					ee_clauses_push(clauses, synth->choose[later][ee_local_option(m + i, l, pq >> 1, pq & 1u)]);

		ee_clauses_push(clauses, 0);
	}

	for (u32 i = 0; i < k; i++)
		for (u32 i2 = i + 1; i2 < k; i2++)
			for (u32 o = 0; o < synth->options[i]; o++)
				ee_clauses_two(clauses, -synth->choose[i][o], -synth->choose[i2][o]);

	for (u32 i = 0; i + 1 < k; i++)
	{
		s32 previous = 0;

		assert(synth->options[i] < synth->options[i + 1]);

		for (u32 o = 0; o < synth->options[i]; o++)
		{
			s32 above = ee_clauses_var(clauses);

			ee_clauses_two(clauses, -synth->choose[i][o], above);
			ee_clauses_two(clauses, -synth->choose[i + 1][o], -above);

			if (previous != 0)
				ee_clauses_two(clauses, -above, previous);

			previous = above;
		}
	}

	ee_sat_init(&synth->solver, clauses->vars);

	synth->solver.deadline = ee_local_until();

	ee_local_synth_flush(synth);
}

static void ee_local_synth_row(LocalSynth* synth, const u64* base, u32 words, u32 t, const u64* targets)
{
	Clauses* clauses = &synth->clauses;
	u32      m       = synth->m;
	u32      k       = synth->k;

	if (synth->rows == synth->capacity)
	{
		synth->capacity = synth->capacity < 64 ? 64 : 2 * synth->capacity;
		synth->x        = (s32*)realloc(synth->x, (size_t)synth->capacity * k * sizeof(s32));

		assert(synth->x != NULL);
	}

	s32* x = synth->x + (size_t)synth->rows * k;

	synth->rows += 1;

	for (u32 i = 0; i < k; i++)
		x[i] = ee_clauses_var(clauses);

	if (synth->split)
		ee_local_split_row(synth, base, words, t, x);

	for (u32 i = 0; i < k && !synth->split; i++)
	{
		const s32* choose = synth->choose[i];
		s32        g      = x[i];
		u32        o      = 0;

		for (u32 l = 1; l < m + i; l++)
		{
			for (u32 j = 0; j < l; j++)
			{
				for (u32 pq = 0; pq < 4; pq++, o++)
				{
					u32 p  = pq >> 1;
					u32 q  = pq & 1u;
					s32 c  = choose[o];
					s32 la = 0;
					s32 lb = 0;
					u32 va = 2;
					u32 vb = 2;

					assert(o == ee_local_option(j, l, p, q));

					if (j < m)
						va = ee_local_bit(base + (size_t)j * words, t) ^ p;
					else
						la = p ? -x[j - m] : x[j - m];

					if (l < m)
						vb = ee_local_bit(base + (size_t)l * words, t) ^ q;
					else
						lb = q ? -x[l - m] : x[l - m];

					if (va == 0 || vb == 0)
					{
						ee_clauses_two(clauses, -c, -g);
						continue;
					}

					s32 lits[4];
					u32 count = 0;

					if (la != 0)
					{
						s32 clause[3] = { -c, -g, la };

						ee_clauses_add(clauses, clause, 3);
					}

					if (lb != 0)
					{
						s32 clause[3] = { -c, -g, lb };

						ee_clauses_add(clauses, clause, 3);
					}

					lits[count++] = -c;
					lits[count++] = g;

					if (la != 0)
						lits[count++] = -la;

					if (lb != 0)
						lits[count++] = -lb;

					ee_clauses_add(clauses, lits, count);
				}
			}
		}

		assert(o == synth->options[i]);
	}

	for (u32 h = 0; h < synth->target_count; h++)
	{
		const s32* vars = synth->out_vars + (size_t)h * synth->out_options;
		u32        bit  = ee_local_bit(targets + (size_t)h * words, t);

		for (u32 o = 0; o < synth->out_options; o++)
		{
			u32 s   = o >> 1;
			u32 pol = o & 1u;

			if (s < m)
			{
				if ((ee_local_bit(base + (size_t)s * words, t) ^ pol) != bit)
				{
					s32 unit = -vars[o];

					ee_clauses_add(clauses, &unit, 1);
				}

				continue;
			}

			s32 literal = pol ? -x[s - m] : x[s - m];

			ee_clauses_two(clauses, -vars[o], bit ? literal : -literal);
		}
	}

	ee_local_synth_flush(synth);
}

static s32 ee_local_synth_solve(LocalSynth* synth, u64 budget, u32* gates, u32* outs)
{
	s32 result = ee_sat_solve(&synth->solver, budget);

	if (result != 1)
		return result;

	for (u32 i = 0; i < synth->k && synth->split; i++)
	{
		for (u32 j = 0; j < synth->m + i; j++)
		{
			if (ee_sat_model(&synth->solver, (u32)synth->left[i][j]))
				gates[4 * i] = j;

			if (ee_sat_model(&synth->solver, (u32)synth->right[i][j]))
				gates[4 * i + 1] = j;
		}

		gates[4 * i + 2] = ee_sat_model(&synth->solver, (u32)synth->flip_left[i]) ? 1u : 0u;
		gates[4 * i + 3] = ee_sat_model(&synth->solver, (u32)synth->flip_right[i]) ? 1u : 0u;

		assert(gates[4 * i] < gates[4 * i + 1]);
	}

	for (u32 i = 0; i < synth->k && !synth->split; i++)
	{
		for (u32 o = 0; o < synth->options[i]; o++)
		{
			if (!ee_sat_model(&synth->solver, (u32)synth->choose[i][o]))
				continue;

			ee_local_option_parts(o, &gates[4 * i], &gates[4 * i + 1], &gates[4 * i + 2], &gates[4 * i + 3]);
			break;
		}
	}

	for (u32 h = 0; h < synth->target_count; h++)
	{
		for (u32 o = 0; o < synth->out_options; o++)
		{
			if (!ee_sat_model(&synth->solver, (u32)synth->out_vars[(size_t)h * synth->out_options + o]))
				continue;

			outs[2 * h]     = o >> 1;
			outs[2 * h + 1] = o & 1u;
			break;
		}
	}

	return 1;
}

static void ee_local_synth_close(LocalSynth* synth)
{
	ee_sat_free(&synth->solver);

	for (u32 i = 0; i < synth->k; i++)
	{
		free(synth->choose[i]);
		free(synth->left[i]);
		free(synth->right[i]);
	}

	free(synth->out_vars);
	free(synth->x);
	free(synth->clauses.items);
}

static s32 ee_local_synth(const u64* base, u32 m, u32 rows, const u64* targets, u32 target_count, u32 k, u64 budget, u32* gates, u32* outs)
{
	LocalSynth* synth = (LocalSynth*)malloc(sizeof(LocalSynth));
	u32         words = (rows + 63) / 64;

	assert(synth != NULL);

	ee_local_synth_open(synth, m, k, target_count);

	for (u32 t = 0; t < rows; t++)
		ee_local_synth_row(synth, base, words, t, targets);

	s32 result = ee_local_synth_solve(synth, budget, gates, outs);

	ee_local_synth_close(synth);
	free(synth);

	return result;
}

static u32 ee_local_lit(u32 signal, u32 inverted)
{
	return (signal << 1) | inverted;
}

static void ee_local_from_net(LocalAig* aig, const Netlist* net)
{
	u32 start[EE_NET_MAX_INPUTS];
	u32 bits = 0;

	for (u32 i = 0; i < net->input_count; i++)
	{
		start[i]  = bits;
		bits     += net->input_widths[i];
	}

	aig->inputs       = bits;
	aig->count        = net->node_count;
	aig->output_count = net->output_count;

	assert(net->node_count <= EE_LOCAL_CAPACITY);

	for (u32 i = 0; i < net->node_count; i++)
	{
		for (u32 k = 0; k < 2; k++)
		{
			Ref ref    = net->nodes[i].inputs[k];
			u32 signal = ref.id == EE_REF_ZERO ? 0 : ref.id < net->input_count ? 1 + start[ref.id] + ref.offset : 1 + bits + (ref.id - net->input_count);

			aig->fan[i][k] = ee_local_lit(signal, ref.inverted);
		}
	}

	for (u32 j = 0; j < net->output_count; j++)
	{
		Ref ref    = net->outputs[j];
		u32 signal = ref.id == EE_REF_ZERO ? 0 : ref.id < net->input_count ? 1 + start[ref.id] + ref.offset : 1 + bits + (ref.id - net->input_count);

		aig->outputs[j] = ee_local_lit(signal, ref.inverted);
	}
}

static Ref ee_local_ref(const Netlist* net, u32 lit)
{
	u32 signal = lit >> 1;
	Ref ref    = ee_ref(EE_REF_ZERO, 0, 0);

	if (signal > 0)
	{
		u32 bit = signal - 1;
		u32 n   = 0;

		for (u32 i = 0; i < net->input_count; i++)
			n += net->input_widths[i];

		if (bit < n)
		{
			u32 port = 0;

			while (bit >= net->input_widths[port])
				bit -= net->input_widths[port++];

			ref = ee_ref(port, 0, bit);
		}
		else
			ref = ee_ref(net->input_count + (bit - n), 0, 0);
	}

	return ee_ref_flip(ref, lit & 1u);
}

static void ee_local_to_net(Netlist* net, const LocalAig* aig)
{
	Netlist shape = *net;

	ee_net_init(net, shape.input_count, shape.input_widths, shape.output_port_count, shape.output_widths);

	for (u32 i = 0; i < aig->count; i++)
	{
		Ref inputs[2] = { ee_local_ref(&shape, aig->fan[i][0]), ee_local_ref(&shape, aig->fan[i][1]) };

		ee_net_add(net, EE_GATE, 2, inputs);
	}

	for (u32 j = 0; j < aig->output_count; j++)
		net->outputs[j] = ee_local_ref(&shape, aig->outputs[j]);
}

static void ee_local_columns(const LocalAig* aig, const Task* task, u64* columns)
{
	u32 words = task->words;

	memset(columns, 0, (size_t)words * sizeof(u64));

	for (u32 b = 0; b < aig->inputs; b++)
		memcpy(columns + (size_t)(1 + b) * words, task->inputs + (size_t)b * words, words * sizeof(u64));

	for (u32 i = 0; i < aig->count; i++)
	{
		u64*       out = columns + (size_t)(1 + aig->inputs + i) * words;
		const u64* a   = columns + (size_t)(aig->fan[i][0] >> 1) * words;
		const u64* b   = columns + (size_t)(aig->fan[i][1] >> 1) * words;
		u64        fa  = (aig->fan[i][0] & 1u) ? ~0ull : 0;
		u64        fb  = (aig->fan[i][1] & 1u) ? ~0ull : 0;

		for (u32 w = 0; w < words; w++)
			out[w] = (a[w] ^ fa) & (b[w] ^ fb);
	}
}

static u32 ee_local_wrong(const LocalAig* aig, const Task* task, const u64* columns, u32 output)
{
	u32        words  = task->words;
	const u64* col    = columns + (size_t)(aig->outputs[output] >> 1) * words;
	const u64* target = task->targets + (size_t)output * words;
	u64        flip   = (aig->outputs[output] & 1u) ? ~0ull : 0;
	u32        wrong  = 0;

	for (u32 w = 0; w < words; w++)
		wrong += ee_popcount_u64((col[w] ^ flip ^ target[w]) & (w + 1 == words ? task->last_mask : ~0ull));

	return wrong;
}

static void ee_local_active(const LocalAig* aig, u8* active)
{
	u32 stack[EE_LOCAL_CAPACITY];
	u32 top = 0;

	memset(active, 0, aig->count);

	for (u32 j = 0; j < aig->output_count; j++)
	{
		u32 signal = aig->outputs[j] >> 1;

		if (signal > aig->inputs && !active[signal - aig->inputs - 1])
		{
			active[signal - aig->inputs - 1] = 1;
			stack[top++]                     = signal - aig->inputs - 1;
		}
	}

	while (top > 0)
	{
		u32 i = stack[--top];

		for (u32 k = 0; k < 2; k++)
		{
			u32 signal = aig->fan[i][k] >> 1;

			if (signal > aig->inputs && !active[signal - aig->inputs - 1])
			{
				active[signal - aig->inputs - 1] = 1;
				stack[top++]                     = signal - aig->inputs - 1;
			}
		}
	}
}

static u32 ee_local_cost(const LocalAig* aig)
{
	u8  active[EE_LOCAL_CAPACITY];
	u32 cost = 0;

	ee_local_active(aig, active);

	for (u32 i = 0; i < aig->count; i++)
		cost += active[i];

	return cost;
}

static bool ee_local_compact(LocalAig* aig)
{
	LocalAig* result = (LocalAig*)malloc(sizeof(LocalAig));

	assert(result != NULL);

	u8  active[EE_LOCAL_CAPACITY];
	u8  state[EE_LOCAL_CAPACITY] = { 0 };
	u32 remap[EE_LOCAL_CAPACITY];
	u32 stack[2 * EE_LOCAL_CAPACITY];
	u32 n = aig->inputs;

	ee_local_active(aig, active);

	result->inputs       = n;
	result->count        = 0;
	result->output_count = aig->output_count;

	for (u32 root = 0; root < aig->count; root++)
	{
		if (!active[root] || state[root] == 2)
			continue;

		u32 top = 0;

		stack[top++] = root;

		while (top > 0)
		{
			u32 i = stack[top - 1];

			if (state[i] == 0)
			{
				state[i] = 1;

				for (u32 k = 0; k < 2; k++)
				{
					u32 signal = aig->fan[i][k] >> 1;

					if (signal <= n)
						continue;

					u32 child = signal - n - 1;

					if (state[child] == 1)
					{
						free(result);
						return false;
					}

					if (state[child] == 0)
						stack[top++] = child;
				}

				continue;
			}

			top--;

			if (state[i] == 2)
				continue;

			state[i] = 2;

			for (u32 k = 0; k < 2; k++)
			{
				u32 signal = aig->fan[i][k] >> 1;

				result->fan[result->count][k] = signal <= n ? aig->fan[i][k] : ee_local_lit(n + 1 + remap[signal - n - 1], aig->fan[i][k] & 1u);
			}

			remap[i] = result->count++;
		}
	}

	for (u32 j = 0; j < aig->output_count; j++)
	{
		u32 signal = aig->outputs[j] >> 1;

		result->outputs[j] = signal <= n ? aig->outputs[j] : ee_local_lit(n + 1 + remap[signal - n - 1], aig->outputs[j] & 1u);
	}

	*aig = *result;

	free(result);

	return true;
}

static void ee_local_say(LocalLog log, void* user, const char* format, ...)
{
	char    text[256];
	va_list args;

	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);

	if (log != NULL)
		log(user, text);
}

static bool ee_local_covers(const u64* outer, const u64* inner, u32 words)
{
	for (u32 w = 0; w < words; w++)
		if ((inner[w] & ~outer[w]) != 0)
			return false;

	return true;
}

static u32 ee_local_ones(const u64* column, u32 words)
{
	u32 count = 0;

	for (u32 w = 0; w < words; w++)
		count += ee_popcount_u64(column[w]);

	return count;
}

static u32 ee_local_apart(const u64* a, const u64* b, const u64* column, u32 words)
{
	u32 a_in  = 0;
	u32 a_out = 0;
	u32 b_in  = 0;
	u32 b_out = 0;

	for (u32 w = 0; w < words; w++)
	{
		a_in  += ee_popcount_u64(a[w] & column[w]);
		a_out += ee_popcount_u64(a[w] & ~column[w]);
		b_in  += ee_popcount_u64(b[w] & column[w]);
		b_out += ee_popcount_u64(b[w] & ~column[w]);
	}

	return a_in * b_out + a_out * b_in;
}

static void ee_local_sort_down(u32* items, u32 count, const u32* keys, u32* scratch)
{
	u32 top = 0;

	for (u32 i = 0; i < count; i++)
		top = keys[items[i]] > top ? keys[items[i]] : top;

	u32* start = (u32*)calloc((size_t)top + 2, sizeof(u32));

	assert(start != NULL);

	for (u32 i = 0; i < count; i++)
		start[top - keys[items[i]] + 1]++;

	for (u32 b = 1; b < top + 2; b++)
		start[b] += start[b - 1];

	for (u32 i = 0; i < count; i++)
		scratch[start[top - keys[items[i]]]++] = items[i];

	memcpy(items, scratch, count * sizeof(u32));
	free(start);
}

static void ee_local_small_gate(u32* gates, u32 i, u32 a, u32 b, u32 p, u32 q)
{
	gates[4 * i]     = a;
	gates[4 * i + 1] = b;
	gates[4 * i + 2] = p;
	gates[4 * i + 3] = q;
}

static s32 ee_local_patch_small(const u64* lits, u32 m, u32 words, const u64* mask, const u64* target, u32* gates, u32* outs)
{
	u32  size     = 2 * m;
	u32* cover    = (u32*)malloc((size_t)(2 * size + 1) * sizeof(u32));
	u32* kill     = (u32*)malloc((size_t)(2 * size + 1) * sizeof(u32));
	u32* fit      = (u32*)malloc((size_t)(size + 1) * sizeof(u32));
	u32* hit      = (u32*)malloc((size_t)(size + 1) * sizeof(u32));
	u32* scratch  = (u32*)malloc((size_t)(size + 1) * sizeof(u32));
	u64* spare    = (u64*)malloc((size_t)4 * words * sizeof(u64));
	u64* goal[2]  = { spare, spare + words };
	u64* ab       = spare + (size_t)2 * words;
	u64* extra    = spare + (size_t)3 * words;
	u32  count[2] = { 0, 0 };
	u32  need[2];
	u32  off[2];
	s32  found    = -1;

	assert(words > 0 && cover != NULL && kill != NULL && fit != NULL && hit != NULL && scratch != NULL && spare != NULL);

	for (u32 o = 0; o < 2; o++)
	{
		for (u32 w = 0; w < words; w++)
			goal[o][w] = (target[w] ^ (o ? ~0ull : 0)) & mask[w];

		need[o] = ee_local_ones(goal[o], words);
		off[o]  = ee_local_ones(mask, words) - need[o];

		u32* list = cover + (size_t)o * size;
		u32* lost = kill + (size_t)o * size;

		for (u32 a = 0; a < size; a++)
		{
			const u64* column = lits + (size_t)a * words;

			if (!ee_local_covers(column, goal[o], words))
				continue;

			lost[a]           = off[o] + need[o] - ee_local_ones(column, words);
			list[count[o]++]  = a;
		}

		ee_local_sort_down(list, count[o], lost, scratch);
	}

	for (u32 o = 0; o < 2 && found < 0; o++)
	{
		const u32* list = cover + (size_t)o * size;
		const u32* lost = kill + (size_t)o * size;

		for (u32 i = 0; i < count[o] && found < 0; i++)
		{
			if (lost[list[i]] < off[o])
				break;

			outs[0] = list[i] >> 1;
			outs[1] = (list[i] & 1u) ^ o;
			found   = 0;
		}
	}

	for (u32 o = 0; o < 2 && found < 0; o++)
	{
		const u32* list = cover + (size_t)o * size;
		const u32* lost = kill + (size_t)o * size;

		for (u32 i = 0; i + 1 < count[o] && found < 0; i++)
		{
			const u64* a = lits + (size_t)list[i] * words;

			for (u32 j = i + 1; j < count[o] && found < 0; j++)
			{
				if (lost[list[i]] + lost[list[j]] < off[o])
					break;

				const u64* b    = lits + (size_t)list[j] * words;
				bool       same = true;

				for (u32 w = 0; w < words && same; w++)
					same = (a[w] & b[w]) == goal[o][w];

				if (!same)
					continue;

				ee_local_small_gate(gates, 0, list[i] >> 1, list[j] >> 1, list[i] & 1u, list[j] & 1u);

				outs[0] = m;
				outs[1] = o;
				found   = 1;
			}
		}
	}

	for (u32 o = 0; o < 2 && found < 0; o++)
	{
		const u32* list = cover + (size_t)o * size;
		const u32* lost = kill + (size_t)o * size;

		for (u32 i = 0; i + 2 < count[o] && found < 0; i++)
		{
			const u64* a = lits + (size_t)list[i] * words;

			for (u32 j = i + 1; j + 1 < count[o] && found < 0; j++)
			{
				if (lost[list[i]] + lost[list[j]] + lost[list[j + 1]] < off[o])
					break;

				const u64* b = lits + (size_t)list[j] * words;

				for (u32 w = 0; w < words; w++)
					ab[w] = a[w] & b[w];

				for (u32 z = j + 1; z < count[o] && found < 0; z++)
				{
					if (lost[list[i]] + lost[list[j]] + lost[list[z]] < off[o])
						break;

					const u64* c    = lits + (size_t)list[z] * words;
					bool       same = true;

					for (u32 w = 0; w < words && same; w++)
						same = (ab[w] & c[w]) == goal[o][w];

					if (!same)
						continue;

					ee_local_small_gate(gates, 0, list[i] >> 1, list[j] >> 1, list[i] & 1u, list[j] & 1u);
					ee_local_small_gate(gates, 1, list[z] >> 1, m, list[z] & 1u, 0);

					outs[0] = m + 1;
					outs[1] = o;
					found   = 2;
				}
			}
		}
	}

	for (u32 o = 0; o < 2 && found < 0; o++)
	{
		const u32* list = cover + (size_t)o * size;

		for (u32 i = 0; i < count[o] && found < 0; i++)
		{
			const u64* x     = lits + (size_t)list[i] * words;
			u32        total = 0;

			for (u32 w = 0; w < words; w++)
				extra[w] = x[w] & ~goal[o][w];

			for (u32 a = 0; a < size; a++)
			{
				const u64* column = lits + (size_t)a * words;
				bool       clear  = true;
				u32        part   = 0;

				for (u32 w = 0; w < words && clear; w++)
					clear = (column[w] & extra[w]) == 0;

				for (u32 w = 0; w < words && clear; w++)
					part += ee_popcount_u64(column[w] & goal[o][w]);

				if (!clear || part == 0)
					continue;

				hit[a]         = part;
				fit[total++]   = a;
			}

			ee_local_sort_down(fit, total, hit, scratch);

			for (u32 p = 0; p + 1 < total && found < 0; p++)
			{
				const u64* a = lits + (size_t)fit[p] * words;

				if (hit[fit[p]] + hit[fit[p + 1]] < need[o])
					break;

				for (u32 q = p + 1; q < total && found < 0; q++)
				{
					if (hit[fit[p]] + hit[fit[q]] < need[o])
						break;

					const u64* b    = lits + (size_t)fit[q] * words;
					bool       full = true;

					for (u32 w = 0; w < words && full; w++)
						full = ((a[w] | b[w]) & goal[o][w]) == goal[o][w];

					if (!full)
						continue;

					ee_local_small_gate(gates, 0, fit[p] >> 1, fit[q] >> 1, (fit[p] & 1u) ^ 1u, (fit[q] & 1u) ^ 1u);
					ee_local_small_gate(gates, 1, list[i] >> 1, m, list[i] & 1u, 1);

					outs[0] = m + 1;
					outs[1] = o;
					found   = 2;
				}
			}
		}
	}

	free(cover);
	free(kill);
	free(fit);
	free(hit);
	free(scratch);
	free(spare);

	return found;
}

static void ee_local_patch_eval(const u64* cols, u32 m, u32 words, const u32* gates, u32 k, const u32* outs, u64* gate, u64* out)
{
	for (u32 i = 0; i < k; i++)
	{
		u32        j  = gates[4 * i];
		u32        l  = gates[4 * i + 1];
		const u64* a  = j < m ? cols + (size_t)j * words : gate + (size_t)(j - m) * words;
		const u64* b  = l < m ? cols + (size_t)l * words : gate + (size_t)(l - m) * words;
		u64        fa = gates[4 * i + 2] ? ~0ull : 0;
		u64        fb = gates[4 * i + 3] ? ~0ull : 0;

		assert(j < m + i && l < m + i);

		for (u32 w = 0; w < words; w++)
			gate[(size_t)i * words + w] = (a[w] ^ fa) & (b[w] ^ fb);
	}

	const u64* source = outs[0] < m ? cols + (size_t)outs[0] * words : gate + (size_t)(outs[0] - m) * words;
	u64        flip   = outs[1] ? ~0ull : 0;

	for (u32 w = 0; w < words; w++)
		out[w] = source[w] ^ flip;
}

static s32 ee_local_patch_sat(const u64* cols, u32 m, u32 rows, u32 words, const u64* mask, const u64* target, const u64* wrong, u32 k, u64 budget, u32* gates, u32* outs, u32* used, u64* conflicts)
{
	u32*        pick    = (u32*)malloc((size_t)rows * sizeof(u32));
	u8*         taken   = (u8*)calloc(rows, 1);
	u32         count   = 0;
	u32         encoded = 0;
	LocalSynth* synth   = (LocalSynth*)malloc(sizeof(LocalSynth));
	u64*        gate    = (u64*)malloc((size_t)k * words * sizeof(u64));
	u64*        out     = (u64*)malloc((size_t)words * sizeof(u64));
	u32         total   = ee_local_ones(wrong, words);
	u32         seen    = 0;
	s32         result  = -1;

	assert(rows > 0 && words == (rows + 63) / 64 && total > 0);
	assert(pick != NULL && taken != NULL && synth != NULL && gate != NULL && out != NULL);

	for (u32 t = 0; t < rows; t++)
	{
		if (!ee_local_bit(wrong, t))
			continue;

		u64 low  = (u64)seen * EE_LOCAL_PATCH_WRONG / total;
		u64 high = (u64)(seen + 1) * EE_LOCAL_PATCH_WRONG / total;

		seen += 1;

		if (low == high)
			continue;

		taken[t]       = 1;
		pick[count++]  = t;
	}

	assert(seen == total && count == (total < EE_LOCAL_PATCH_WRONG ? total : EE_LOCAL_PATCH_WRONG));

	for (u32 s = 0; s < EE_LOCAL_PATCH_SEED; s++)
	{
		u32 t = (2 * s + 1) * rows / (2 * EE_LOCAL_PATCH_SEED);

		if (taken[t])
			continue;

		taken[t]       = 1;
		pick[count++]  = t;
	}

	ee_local_synth_open(synth, m, k, 1);

	for (;;)
	{
		if (synth->solver.conflicts >= budget || (ee_local_until() != 0 && clock() >= ee_local_until()))
		{
			result = -1;
			break;
		}

		for (; encoded < count; encoded++)
			ee_local_synth_row(synth, cols, words, pick[encoded], target);

		result = ee_local_synth_solve(synth, budget - synth->solver.conflicts, gates, outs);

		if (result != 1)
			break;

		u32 added = 0;

		ee_local_patch_eval(cols, m, words, gates, k, outs, gate, out);

		for (u32 t = 0; t < rows && added < EE_LOCAL_PATCH_STEP; t++)
		{
			if (((out[t >> 6] ^ target[t >> 6]) & mask[t >> 6] & (1ull << (t & 63))) == 0)
				continue;

			assert(!taken[t]);

			taken[t]       = 1;
			pick[count++]  = t;
			added         += 1;
		}

		if (added == 0)
			break;
	}

	*used      = count;
	*conflicts = synth->solver.conflicts;

	ee_local_synth_close(synth);

	free(pick);
	free(taken);
	free(synth);
	free(gate);
	free(out);

	return result;
}

static void ee_local_patch_install(LocalAig* aig, u32 h, const u32* signals, u32 m, u32 k, const u32* gates, const u32* outs)
{
	u32 first = 1 + aig->inputs + aig->count;

	assert(aig->count + k <= EE_LOCAL_CAPACITY);

	for (u32 i = 0; i < k; i++)
	{
		u32 j = gates[4 * i];
		u32 l = gates[4 * i + 1];

		assert(j < m + i && l < m + i);

		aig->fan[aig->count][0] = ee_local_lit(j < m ? signals[j] : first + (j - m), gates[4 * i + 2]);
		aig->fan[aig->count][1] = ee_local_lit(l < m ? signals[l] : first + (l - m), gates[4 * i + 3]);
		aig->count++;
	}

	aig->outputs[h] = ee_local_lit(outs[0] < m ? signals[outs[0]] : first + (outs[0] - m), outs[1]);
}

static u32 ee_local_cone(LocalAig* aig, u32 h, u8* cone)
{
	u8  after[EE_LOCAL_CAPACITY];
	u32 driver = aig->outputs[h];
	u32 count  = 0;

	ee_local_active(aig, cone);

	aig->outputs[h] = 0;

	ee_local_active(aig, after);

	aig->outputs[h] = driver;

	for (u32 i = 0; i < aig->count; i++)
	{
		cone[i]  = cone[i] && !after[i];
		count   += cone[i];
	}

	return count;
}

static u32 ee_local_patch_cost(const LocalAig* aig, u32 h, const u32* signals, u32 m, u32 k, const u32* gates, const u32* outs)
{
	LocalAig* trial = (LocalAig*)malloc(sizeof(LocalAig));

	assert(trial != NULL);

	*trial = *aig;

	ee_local_patch_install(trial, h, signals, m, k, gates, outs);
	ee_local_compact(trial);

	u32 cost = ee_local_cost(trial);

	free(trial);

	return cost;
}

static u32 ee_local_outside(const LocalAig* aig, const u8* cone, const u32* signals, const u64* columns, u32 count, u32 stride, u32* kept_signals, u64* kept_columns)
{
	u32 n    = aig->inputs;
	u32 kept = 0;

	for (u32 s = 0; s < count; s++)
	{
		u32 signal = signals[s];

		if (signal > n && cone[signal - n - 1])
			continue;

		memcpy(kept_columns + (size_t)kept * stride, columns + (size_t)s * stride, stride * sizeof(u64));

		kept_signals[kept++] = signal;
	}

	return kept;
}

static s32 ee_local_patch_free(LocalAig* aig, u32 h, u64* cols, u32* signals, u32* width, const Task* task, u32 words, const u64* mask, const u64* target, const u64* wrong, u32 k, u32* gates, u32* outs)
{
	u8  cone[EE_LOCAL_CAPACITY];
	u32 freed = ee_local_cone(aig, h, cone);

	assert(k >= 1 && k <= EE_LOCAL_PATCH_K && *width <= EE_LOCAL_PATCH_SIGNALS);

	if (freed == 0)
		return -1;

	u32* keep_signals = (u32*)malloc((size_t)*width * sizeof(u32));
	u64* keep_cols    = (u64*)malloc((size_t)*width * words * sizeof(u64));
	u32  kept         = ee_local_outside(aig, cone, signals, cols, *width, words, keep_signals, keep_cols);
	u32  cost         = ee_local_patch_cost(aig, h, signals, *width, k, gates, outs);
	s32  chosen       = -1;

	assert(keep_signals != NULL && keep_cols != NULL);

	for (u32 size = k; size <= k + 1 && size <= EE_LOCAL_PATCH_K && size < k + freed && kept >= 2 && chosen < 0; size++)
	{
		u32 trial_gates[4 * EE_LOCAL_PATCH_K];
		u32 trial_outs[2];
		u32 used   = 0;
		u64 spent  = 0;
		s32 result = ee_local_patch_sat(keep_cols, kept, task->rows, words, mask, target, wrong, size, EE_LOCAL_FREE, trial_gates, trial_outs, &used, &spent);

		if (result != 1 || ee_local_patch_cost(aig, h, keep_signals, kept, size, trial_gates, trial_outs) >= cost)
			continue;

		memcpy(cols, keep_cols, (size_t)kept * words * sizeof(u64));
		memcpy(signals, keep_signals, kept * sizeof(u32));
		memcpy(gates, trial_gates, 4 * size * sizeof(u32));

		outs[0] = trial_outs[0];
		outs[1] = trial_outs[1];
		*width  = kept;
		chosen  = (s32)size;
	}

	free(keep_signals);
	free(keep_cols);

	return chosen;
}

static bool ee_local_patch_family(LocalAig* aig, const Task* task, LocalLog log, void* user, u64 family)
{
	u32  words    = task->words;
	u64* columns  = (u64*)malloc((size_t)EE_LOCAL_SIGNALS * words * sizeof(u64));
	u64* spare    = (u64*)malloc((size_t)9 * words * sizeof(u64));
	u64* mask     = spare;
	u64* wrong    = spare + (size_t)words;
	u64* norm     = spare + (size_t)2 * words;
	u64* rise     = spare + (size_t)3 * words;
	u64* fall     = spare + (size_t)4 * words;
	u64* keep_on  = spare + (size_t)5 * words;
	u64* keep_off = spare + (size_t)6 * words;
	u64* on       = spare + (size_t)7 * words;
	u64* off      = spare + (size_t)8 * words;
	bool changed  = false;

	assert(columns != NULL && spare != NULL && words == (task->rows + 63) / 64);

	for (u32 w = 0; w < words; w++)
		mask[w] = w + 1 == words ? task->last_mask : ~0ull;

	for (u32 h = 0; h < aig->output_count; h++)
	{
		ee_local_columns(aig, task, columns);

		if (ee_local_wrong(aig, task, columns, h) == 0)
			continue;

		const u64* target = task->targets + (size_t)h * words;
		const u64* driver = columns + (size_t)(aig->outputs[h] >> 1) * words;
		u64        flip   = (aig->outputs[h] & 1u) ? ~0ull : 0;
		u32        ones   = 0;

		for (u32 w = 0; w < words; w++)
		{
			wrong[w]  = (driver[w] ^ flip ^ target[w]) & mask[w];
			ones     += ee_popcount_u64(target[w] & mask[w]);
		}

		if (ones == 0 || ones == task->rows)
		{
			aig->outputs[h] = ee_local_lit(0, ones != 0);
			changed         = true;

			ee_local_say(log, user, "patch output %u: constant", h);
			continue;
		}

		u8  active[EE_LOCAL_CAPACITY];
		u32 signals[EE_LOCAL_SIGNALS];
		u32 m = 0;

		ee_local_active(aig, active);

		for (u32 b = 0; b < aig->inputs; b++)
			signals[m++] = 1 + b;

		for (u32 i = 0; i < aig->count; i++)
			if (active[i])
				signals[m++] = 1 + aig->inputs + i;

		u32* uniq  = (u32*)malloc((size_t)m * sizeof(u32));
		u64* lits  = (u64*)malloc((size_t)2 * m * words * sizeof(u64));
		u64* norms = (u64*)malloc((size_t)m * words * sizeof(u64));
		u32  n     = 0;
		s32  home  = -1;

		assert(uniq != NULL && lits != NULL && norms != NULL);

		for (u32 s = 0; s < m; s++)
		{
			const u64* column = columns + (size_t)signals[s] * words;
			u64        turn   = (column[0] & 1u) ? ~0ull : 0;
			bool       empty  = true;

			for (u32 w = 0; w < words; w++)
			{
				norm[w]  = (column[w] ^ turn) & mask[w];
				empty    = empty && norm[w] == 0;
			}

			if (empty)
				continue;

			s32 twin = -1;

			for (u32 u = 0; u < n && twin < 0; u++)
				if (memcmp(norms + (size_t)u * words, norm, words * sizeof(u64)) == 0)
					twin = (s32)u;

			if (twin < 0)
			{
				twin    = (s32)n;
				uniq[n] = signals[s];

				memcpy(norms + (size_t)n * words, norm, words * sizeof(u64));

				for (u32 w = 0; w < words; w++)
				{
					lits[(size_t)(2 * n) * words + w]     = column[w] & mask[w];
					lits[(size_t)(2 * n + 1) * words + w] = ~column[w] & mask[w];
				}

				n++;
			}

			if (signals[s] == (aig->outputs[h] >> 1))
				home = twin;
		}

		u32  gates[4 * EE_LOCAL_PATCH_K];
		u32  outs[2];
		u32  reduced[EE_LOCAL_PATCH_SIGNALS];
		u32  r     = 0;
		s32  k     = ee_local_patch_small(lits, n, words, mask, target, gates, outs);
		u32* chose = uniq;
		u32  width = n;

		if (k >= 0)
			ee_local_say(log, user, "patch output %u: k = %d by enumeration over %u signals", h, k, n);

		if (k >= 0 && home >= 0)
		{
			u8   cone[EE_LOCAL_CAPACITY];
			u32* outside = (u32*)malloc((size_t)n * sizeof(u32));
			u64* kept    = (u64*)malloc((size_t)2 * n * words * sizeof(u64));
			u32  count   = 0;

			assert(outside != NULL && kept != NULL);

			if (ee_local_cone(aig, h, cone) > 0)
				count = ee_local_outside(aig, cone, uniq, lits, n, 2 * words, outside, kept);

			u32 trial_gates[4 * EE_LOCAL_PATCH_K];
			u32 trial_outs[2];
			s32 other = count > 0 ? ee_local_patch_small(kept, count, words, mask, target, trial_gates, trial_outs) : -1;

			if (other >= 0 && ee_local_patch_cost(aig, h, outside, count, (u32)other, trial_gates, trial_outs) < ee_local_patch_cost(aig, h, uniq, n, (u32)k, gates, outs))
			{
				ee_local_say(log, user, "patch output %u: k = %d by enumeration without the cone of the old driver", h, other);

				memcpy(uniq, outside, count * sizeof(u32));
				memcpy(gates, trial_gates, 4 * (u32)other * sizeof(u32));

				outs[0] = trial_outs[0];
				outs[1] = trial_outs[1];
				width   = count;
				k       = other;
			}

			free(outside);
			free(kept);
		}

		if (k < 0)
		{
			u64* score  = (u64*)malloc((size_t)(n + 1) * sizeof(u64));
			u8*  inside = (u8*)calloc(n + 1, 1);
			u64* cols   = (u64*)malloc((size_t)EE_LOCAL_PATCH_SIGNALS * words * sizeof(u64));

			assert(score != NULL && inside != NULL && cols != NULL);

			for (u32 w = 0; w < words; w++)
			{
				on[w]       = target[w] & mask[w];
				off[w]      = ~target[w] & mask[w];
				rise[w]     = wrong[w] & on[w];
				fall[w]     = wrong[w] & off[w];
				keep_on[w]  = ~wrong[w] & on[w];
				keep_off[w] = ~wrong[w] & off[w];
			}

			for (u32 u = 0; u < n; u++)
			{
				const u64* column  = lits + (size_t)(2 * u) * words;
				u64        primary = (u64)ee_local_apart(rise, keep_off, column, words) + ee_local_apart(fall, keep_on, column, words);

				score[u] = (primary << 32) | ee_local_apart(on, off, column, words);
			}

			u32 room = n < EE_LOCAL_PATCH_SIGNALS ? n : EE_LOCAL_PATCH_SIGNALS;
			u32 kept = 0;

			if (home >= 0)
			{
				inside[home]  = 1;
				kept         += 1;
			}

			while (kept < room)
			{
				s32 best = -1;

				for (u32 u = 0; u < n; u++)
					if (!inside[u] && (best < 0 || score[u] > score[best]))
						best = (s32)u;

				inside[best]  = 1;
				kept         += 1;
			}

			for (u32 u = 0; u < n; u++)
			{
				if (!inside[u])
					continue;

				memcpy(cols + (size_t)r * words, lits + (size_t)(2 * u) * words, words * sizeof(u64));

				reduced[r++] = uniq[u];
			}

			chose = reduced;
			width = r;

			u64 key   = family == EE_LOCAL_NO_FAMILY ? family : (family << 8) | h;
			u32 first = 3;
			u32 last  = EE_LOCAL_PATCH_K;

			ee_local_floor_get(key, &first, &last);

			if (first > 3 || last < EE_LOCAL_PATCH_K)
				ee_local_say(log, user, "patch output %u: sibling bound, k from %u to %u", h, first, last);

			u8   settled[EE_LOCAL_PATCH_K + 1] = { 0 };
			bool stop                          = false;
			bool hopeless                      = false;

			for (u64 budget = EE_LOCAL_BUDGET_START; k < 0 && !stop; budget *= EE_LOCAL_BUDGET_GROW)
			{
				bool open = false;

				u32 top    = last < EE_LOCAL_PATCH_K ? last : EE_LOCAL_PATCH_K;
				u32 low    = EE_LOCAL_PATCH_DOWN ? (top < EE_LOCAL_PATCH_LOW ? top : EE_LOCAL_PATCH_LOW) : top;
				u32 order[2 * EE_LOCAL_PATCH_K + 2];
				u32 steps  = 0;

				for (u32 size = first; size <= low; size++)
					order[steps++] = size;

				for (u32 size = top; size > low && size >= first; size--)
					order[steps++] = size;

				for (u32 step = 0; step < steps && !stop; step++)
				{
					u32  size    = order[step];
					bool falling = size > low;

					if (settled[size] || (k >= 0 && (!falling || size >= (u32)k)) || (hopeless && falling))
						continue;

					if (aig->count + size > EE_LOCAL_CAPACITY || (ee_local_until() != 0 && clock() >= ee_local_until()))
					{
						stop = true;
						break;
					}

					u32     trial_gates[4 * EE_LOCAL_PATCH_K];
					u32     trial_outs[2];
					u32     used   = 0;
					u64     spent  = 0;
					clock_t start  = clock();
					s32     result = ee_local_patch_sat(cols, r, task->rows, words, mask, target, wrong, size, budget, trial_gates, trial_outs, &used, &spent);

					ee_local_say(log, user, "patch output %u: k = %u %s, budget %llu, %u of %u rows, %u signals, %llu conflicts, %.1f s", h, size, result == 1 ? "SAT" : result == 0 ? "UNSAT" : "unknown", (unsigned long long)budget, used, task->rows, r, (unsigned long long)spent, (f64)(clock() - start) / CLOCKS_PER_SEC);

					if (result == 1)
					{
						k = (s32)size;

						memcpy(gates, trial_gates, sizeof(trial_gates));
						memcpy(outs, trial_outs, sizeof(trial_outs));

						if (!falling)
							break;
					}
					else if (result == 0)
					{
						for (u32 below = first; below <= size; below++)
							settled[below] = 1;

						if (k >= 0)
							break;
					}
					else
					{
						hopeless = hopeless || (falling && k < 0 && EE_LOCAL_PATCH_GIVE_UP && ee_local_give_up);
						open     = open || !hopeless || !falling;

						if (k >= 0)
							break;

						if (falling)
							break;
					}

					if (result != -1 || (spent >= budget && budget >= EE_LOCAL_BUDGET_MAX))
						ee_local_floor_note(key, size, result);
				}

				if (k >= 0)
					break;

				if (!open || budget >= EE_LOCAL_BUDGET_MAX)
					break;
			}

			if (k > 0 && home >= 0)
			{
				s32 other = ee_local_patch_free(aig, h, cols, reduced, &r, task, words, mask, target, wrong, (u32)k, gates, outs);

				if (other > 0)
				{
					ee_local_say(log, user, "patch output %u: k = %d without the cone of the old driver", h, other);

					k = other;
				}

				width = r;
			}

			free(score);
			free(inside);
			free(cols);
		}

		if (k >= 0 && aig->count + (u32)k <= EE_LOCAL_CAPACITY)
		{
			ee_local_patch_install(aig, h, chose, width, (u32)k, gates, outs);

			changed = true;
		}

		free(uniq);
		free(lits);
		free(norms);
	}

	ee_local_compact(aig);
	free(columns);
	free(spare);

	return changed;
}

static bool ee_local_patch(LocalAig* aig, const Task* task, LocalLog log, void* user)
{
	return ee_local_patch_family(aig, task, log, user, EE_LOCAL_NO_FAMILY);
}

static bool ee_local_depends(const LocalAig* aig, u32 signal, const u8* member)
{
	u32 stack[EE_LOCAL_CAPACITY];
	u8  seen[EE_LOCAL_CAPACITY] = { 0 };
	u32 top = 0;
	u32 n   = aig->inputs;

	if (signal <= n)
		return false;

	stack[top++] = signal - n - 1;

	while (top > 0)
	{
		u32 i = stack[--top];

		if (seen[i])
			continue;

		seen[i] = 1;

		for (u32 k = 0; k < 2; k++)
		{
			u32 child = aig->fan[i][k] >> 1;

			if (child <= n)
				continue;

			if (member[child - n - 1])
				return true;

			stack[top++] = child - n - 1;
		}
	}

	return false;
}

typedef struct LocalWindow
{
	u32 seed;
	u32 count;
	u32 nodes[EE_LOCAL_NODES];
	u32 leaves[EE_LOCAL_LEAVES];
	u32 leaf_count;
	u32 roots[EE_LOCAL_NODES];
	u32 root_count;
	u32 pattern_count;
	u32 leaf_flip[EE_LOCAL_LEAVES];
	u32 root_flip[EE_LOCAL_NODES];
	u32 bound;
	u64 base[EE_LOCAL_LEAVES * EE_LOCAL_WORDS];
	u64 targets[EE_LOCAL_NODES * EE_LOCAL_WORDS];
	u64 key;
} LocalWindow;

static const u64 ee_local_low[6] = { 0x5555555555555555ull, 0x3333333333333333ull, 0x0F0F0F0F0F0F0F0Full, 0x00FF00FF00FF00FFull, 0x0000FFFF0000FFFFull, 0x00000000FFFFFFFFull };

static u32 ee_local_table_words(u32 n)
{
	return n > 6 ? 1u << (n - 6) : 1u;
}

static u64 ee_local_low_word(u32 i, u32 w)
{
	if (i < 6)
		return ee_local_low[i];

	return ((w >> (i - 6)) & 1u) ? 0 : ~0ull;
}

static u64 ee_local_down_word(const u64* table, u32 i, u32 w, u32 tw)
{
	if (i < 6)
		return table[w] >> (1u << i);

	u32 step = 1u << (i - 6);

	return w + step < tw ? table[w + step] : 0;
}

static u32 ee_local_table_count(const u64* table, u32 tw)
{
	u32 count = 0;

	for (u32 w = 0; w < tw; w++)
		count += ee_popcount_u64(table[w]);

	return count;
}

static s32 ee_local_table_compare(const u64* a, const u64* b, u32 tw)
{
	for (u32 w = tw; w-- > 0;)
	{
		if (a[w] != b[w])
			return a[w] < b[w] ? -1 : 1;
	}

	return 0;
}

static bool ee_local_table_pair(const u64* a, const u64* b, const u64* care, u32 flip, u32 tw)
{
	for (u32 w = 0; w < tw; w++)
	{
		u64 want = flip ? care[w] & ~b[w] : b[w];

		if (a[w] != want)
			return false;
	}

	return true;
}

static bool ee_local_table_literal(const u64* v, const u64* care, u32 i, u32 flip, u32 tw)
{
	for (u32 w = 0; w < tw; w++)
	{
		u64 want = flip ? ~ee_local_low_word(i, w) : ee_local_low_word(i, w);

		if (v[w] != (care[w] & want))
			return false;
	}

	return true;
}

static void ee_local_move(u32 n, const u64* care, const u64 value[][EE_LOCAL_WORDS], u32 roots, const u32* src, const u32* neg, u64* moved_care, u64 moved[][EE_LOCAL_WORDS])
{
	u32 tw = ee_local_table_words(n);

	memset(moved_care, 0, EE_LOCAL_WORDS * sizeof(u64));

	for (u32 o = 0; o < roots; o++)
		memset(moved[o], 0, EE_LOCAL_WORDS * sizeof(u64));

	for (u32 w = 0; w < tw; w++)
	{
		for (u64 bits = care[w]; bits != 0; bits &= bits - 1)
		{
			u32 a = 64 * w + (u32)_tzcnt_u64(bits);
			u32 b = 0;

			for (u32 i = 0; i < n; i++)
				b |= (((a >> src[i]) & 1u) ^ neg[i]) << i;

			moved_care[b >> 6] |= 1ull << (b & 63);

			for (u32 o = 0; o < roots; o++)
				moved[o][b >> 6] |= ((value[o][a >> 6] >> (a & 63)) & 1ull) << (b & 63);
		}
	}
}

static u32 ee_local_bound(u32 n, const u64* care, const u64 value[][EE_LOCAL_WORDS], u32 roots)
{
	u32 tw       = ee_local_table_words(n);
	u32 distinct = 0;
	u32 support  = 0;
	u32 widest   = 0;

	for (u32 o = 0; o < roots; o++)
	{
		const u64* v       = value[o];
		bool       trivial = ee_local_table_pair(v, care, care, 0, tw) || ee_local_table_pair(v, care, care, 1, tw);

		for (u32 i = 0; i < n && !trivial; i++)
			trivial = ee_local_table_literal(v, care, i, 0, tw) || ee_local_table_literal(v, care, i, 1, tw);

		for (u32 p = 0; p < o && !trivial; p++)
			trivial = ee_local_table_pair(value[p], v, care, 0, tw) || ee_local_table_pair(value[p], v, care, 1, tw);

		if (trivial)
			continue;

		u32 essential = 0;

		for (u32 i = 0; i < n; i++)
		{
			u64 differ = 0;

			for (u32 w = 0; w < tw; w++)
				differ |= (v[w] ^ ee_local_down_word(v, i, w, tw)) & care[w] & ee_local_low_word(i, w) & ee_local_down_word(care, i, w, tw);

			if (differ == 0)
				continue;

			essential += 1;
			support   |= 1u << i;
		}

		distinct += 1;
		widest    = essential > widest ? essential : widest;
	}

	u32 bound = distinct;
	u32 width = (u32)ee_popcount_u64(support);

	if (width > 2 * distinct)
		bound = width - distinct;

	if (widest > bound + 1)
		bound = widest - 1;

	return bound;
}

static void ee_local_canon(LocalWindow* window, const u64* care, u64 value[][EE_LOCAL_WORDS])
{
	u32 n         = window->leaf_count;
	u32 roots     = window->root_count;
	u32 tw        = ee_local_table_words(n);
	u32 total     = ee_local_table_count(care, tw);
	u32 cap       = n > 6 ? EE_LOCAL_CANON_WIDE : EE_LOCAL_CANON_TRIES;
	u32 fact[9]   = { 1, 1, 2, 6, 24, 120, 720, 5040, 40320 };
	u32 root_turn[EE_LOCAL_NODES];
	u32 root_tie[EE_LOCAL_NODES];
	u32 leaf_turn[EE_LOCAL_LEAVES];
	u32 leaf_tie[EE_LOCAL_LEAVES];
	u64 sig[EE_LOCAL_LEAVES];
	u32 order[EE_LOCAL_LEAVES];
	u32 best_src[EE_LOCAL_LEAVES];
	u32 best_neg[EE_LOCAL_LEAVES];
	u32 best_rank[EE_LOCAL_NODES];
	u32 best_flip[EE_LOCAL_NODES];
	u64 best_care[EE_LOCAL_WORDS];
	u64 best[EE_LOCAL_NODES][EE_LOCAL_WORDS];
	u32 ties      = 0;
	u32 limit     = 1;

	assert(n <= EE_LOCAL_LEAVES && roots <= EE_LOCAL_NODES && tw <= EE_LOCAL_WORDS);

	for (u32 o = 0; o < roots; o++)
	{
		u32 ones = ee_local_table_count(value[o], tw);

		root_turn[o] = 2 * ones > total;
		root_tie[o]  = 2 * ones == total;

		for (u32 w = 0; w < tw && root_turn[o]; w++)
			value[o][w] = care[w] & ~value[o][w];
	}

	for (u32 x = 0; x < n; x++)
	{
		u32 c1 = 0;
		u32 s1 = 0;
		u32 s0 = 0;

		for (u32 w = 0; w < tw; w++)
		{
			u64 high = ~ee_local_low_word(x, w);

			c1 += (u32)ee_popcount_u64(care[w] & high);

			for (u32 o = 0; o < roots; o++)
			{
				if (root_tie[o])
					continue;

				s1 += (u32)ee_popcount_u64(value[o][w] & high);
				s0 += (u32)ee_popcount_u64(value[o][w] & ~high);
			}
		}

		u32 a1 = c1 * 4096 + s1;
		u32 a0 = (total - c1) * 4096 + s0;

		assert(s1 < 4096 && s0 < 4096);

		leaf_turn[x]  = a1 > a0;
		leaf_tie[x]   = a1 == a0;
		sig[x]        = a1 < a0 ? ((u64)a1 << 32) | a0 : ((u64)a0 << 32) | a1;
		ties         += leaf_tie[x];
	}

	for (u32 i = 0; i < n; i++)
	{
		u32 j = i;

		while (j > 0 && sig[order[j - 1]] > sig[i])
		{
			order[j] = order[j - 1];
			j--;
		}

		order[j] = i;
	}

	for (u32 i = 0; i < ties && limit <= cap; i++)
		limit *= 2;

	for (u32 g = 0, e = 0; g < n && limit <= cap; g = e)
	{
		for (e = g + 1; e < n && sig[order[e]] == sig[order[g]]; e++)
			;

		limit *= fact[e - g];
	}

	limit = limit < cap ? limit : cap;

	for (u32 t = 0; t < limit; t++)
	{
		u32 rest = t;
		u32 neg_of[EE_LOCAL_LEAVES];
		u32 src[EE_LOCAL_LEAVES];
		u32 neg[EE_LOCAL_LEAVES];
		u32 flip[EE_LOCAL_NODES];
		u32 rank[EE_LOCAL_NODES];
		u64 moved_care[EE_LOCAL_WORDS];
		u64 moved[EE_LOCAL_NODES][EE_LOCAL_WORDS];

		for (u32 x = 0; x < n; x++)
		{
			neg_of[x] = leaf_turn[x];

			if (!leaf_tie[x])
				continue;

			neg_of[x] ^= rest & 1u;
			rest     >>= 1;
		}

		for (u32 g = 0, e = 0; g < n; g = e)
		{
			u32 pool[EE_LOCAL_LEAVES];

			for (e = g + 1; e < n && sig[order[e]] == sig[order[g]]; e++)
				;

			u32 size  = e - g;
			u32 index = rest % fact[size];

			rest /= fact[size];

			for (u32 p = 0; p < size; p++)
				pool[p] = order[g + p];

			for (u32 p = 0; p < size; p++)
			{
				u32 digit = index / fact[size - 1 - p];

				index      %= fact[size - 1 - p];
				src[g + p]  = pool[digit];

				for (u32 q = digit; q + 1 < size - p; q++)
					pool[q] = pool[q + 1];
			}
		}

		for (u32 i = 0; i < n; i++)
			neg[i] = neg_of[src[i]];

		ee_local_move(n, care, (const u64(*)[EE_LOCAL_WORDS])value, roots, src, neg, moved_care, moved);

		for (u32 o = 0; o < roots; o++)
		{
			u64 other[EE_LOCAL_WORDS];

			for (u32 w = 0; w < tw; w++)
				other[w] = moved_care[w] & ~moved[o][w];

			flip[o] = root_tie[o] && ee_local_table_compare(other, moved[o], tw) < 0;

			if (flip[o])
				memcpy(moved[o], other, tw * sizeof(u64));
		}

		for (u32 o = 0; o < roots; o++)
		{
			u32 j = o;

			while (j > 0 && ee_local_table_compare(moved[rank[j - 1]], moved[o], tw) > 0)
			{
				rank[j] = rank[j - 1];
				j--;
			}

			rank[j] = o;
		}

		s32 compare = t == 0 ? -1 : ee_local_table_compare(moved_care, best_care, tw);

		for (u32 j = 0; j < roots && compare == 0; j++)
			compare = ee_local_table_compare(moved[rank[j]], best[j], tw);

		if (compare >= 0)
			continue;

		memcpy(best_care, moved_care, sizeof(best_care));

		for (u32 j = 0; j < roots; j++)
			memcpy(best[j], moved[rank[j]], sizeof(best[j]));

		memcpy(best_src, src, sizeof(best_src));
		memcpy(best_neg, neg, sizeof(best_neg));
		memcpy(best_rank, rank, sizeof(best_rank));
		memcpy(best_flip, flip, sizeof(best_flip));
	}

	u32 leaves[EE_LOCAL_LEAVES];
	u32 nodes[EE_LOCAL_NODES];

	memcpy(leaves, window->leaves, sizeof(leaves));
	memcpy(nodes, window->roots, sizeof(nodes));

	window->pattern_count = ee_local_table_count(best_care, tw);

	u32 stride = (window->pattern_count + 63) / 64;

	memset(window->base, 0, sizeof(window->base));
	memset(window->targets, 0, sizeof(window->targets));

	for (u32 i = 0; i < n; i++)
	{
		window->leaves[i]    = leaves[best_src[i]];
		window->leaf_flip[i] = best_neg[i];
	}

	for (u32 j = 0; j < roots; j++)
	{
		window->roots[j]     = nodes[best_rank[j]];
		window->root_flip[j] = root_turn[best_rank[j]] ^ best_flip[best_rank[j]];
	}

	u32 t = 0;

	for (u32 w = 0; w < tw; w++)
	{
		for (u64 bits = best_care[w]; bits != 0; bits &= bits - 1, t++)
		{
			u32 a = 64 * w + (u32)_tzcnt_u64(bits);

			for (u32 i = 0; i < n; i++)
				window->base[i * stride + (t >> 6)] |= (u64)((a >> i) & 1u) << (t & 63);

			for (u32 j = 0; j < roots; j++)
				window->targets[j * stride + (t >> 6)] |= ((best[j][a >> 6] >> (a & 63)) & 1ull) << (t & 63);
		}
	}

	assert(t == window->pattern_count);

	window->bound = ee_local_bound(n, best_care, (const u64(*)[EE_LOCAL_WORDS])best, roots);

	u64 key = ee_local_mix(ee_local_mix(ee_local_mix(ee_local_mix(n > 6 ? 3 : 2, window->count), n), window->pattern_count), roots);

	for (u32 w = 0; w < tw; w++)
		key = ee_local_mix(key, best_care[w]);

	for (u32 j = 0; j < roots; j++)
		for (u32 w = 0; w < tw; w++)
			key = ee_local_mix(key, best[j][w]);

	window->key = key | 1;
}

static void ee_local_observable(const LocalAig* aig, const Task* task, const u64* columns, u32 node, u64* obs)
{
	u32  words   = task->words;
	u32  signals = 1 + aig->inputs + aig->count;
	u32  first   = 1 + aig->inputs + node;
	u64* alt     = (u64*)malloc((size_t)signals * words * sizeof(u64));

	assert(alt != NULL);

	memcpy(alt, columns, (size_t)signals * words * sizeof(u64));

	for (u32 w = 0; w < words; w++)
		alt[(size_t)first * words + w] = ~columns[(size_t)first * words + w];

	for (u32 i = node + 1; i < aig->count; i++)
	{
		u64*       out = alt + (size_t)(1 + aig->inputs + i) * words;
		const u64* a   = alt + (size_t)(aig->fan[i][0] >> 1) * words;
		const u64* b   = alt + (size_t)(aig->fan[i][1] >> 1) * words;
		u64        fa  = (aig->fan[i][0] & 1u) ? ~0ull : 0;
		u64        fb  = (aig->fan[i][1] & 1u) ? ~0ull : 0;

		for (u32 w = 0; w < words; w++)
			out[w] = (a[w] ^ fa) & (b[w] ^ fb);
	}

	for (u32 w = 0; w < words; w++)
	{
		u64 seen = 0;

		for (u32 j = 0; j < aig->output_count; j++)
		{
			u32 signal  = aig->outputs[j] >> 1;
			seen       |= alt[(size_t)signal * words + w] ^ columns[(size_t)signal * words + w];
		}

		obs[w] = seen & (w + 1 == words ? task->last_mask : ~0ull);
	}

	free(alt);
}

static bool ee_local_window_build(const LocalAig* aig, const Task* task, const u64* columns, u32 seed, u32 size, LocalWindow* window, u8* member)
{
	u32 n = aig->inputs;

	memset(member, 0, aig->count);

	window->seed       = seed;
	window->count      = 0;
	window->leaf_count = 0;
	window->root_count = 0;

	window->nodes[window->count++] = seed;
	member[seed]                   = 1;

	for (u32 front = 0; front < window->count && window->count < size; front++)
	{
		u32 i = window->nodes[front];

		for (u32 k = 0; k < 2 && window->count < size; k++)
		{
			u32 signal = aig->fan[i][k] >> 1;

			if (signal > n && !member[signal - n - 1])
			{
				member[signal - n - 1]         = 1;
				window->nodes[window->count++] = signal - n - 1;
			}
		}

		for (u32 u = 0; u < aig->count && window->count < size; u++)
		{
			if (member[u] || ((aig->fan[u][0] >> 1) != n + 1 + i && (aig->fan[u][1] >> 1) != n + 1 + i))
				continue;

			member[u]                      = 1;
			window->nodes[window->count++] = u;
		}
	}

	if (window->count < size)
		return false;

	for (u32 w = 0; w < window->count; w++)
	{
		for (u32 k = 0; k < 2; k++)
		{
			u32 signal = aig->fan[window->nodes[w]][k] >> 1;

			if (signal > n && member[signal - n - 1])
				continue;

			bool known = false;

			for (u32 x = 0; x < window->leaf_count; x++)
				known = known || window->leaves[x] == signal;

			if (known)
				continue;

			if (window->leaf_count == EE_LOCAL_LEAVES)
				return false;

			window->leaves[window->leaf_count++] = signal;
		}
	}

	for (u32 x = 0; x < window->leaf_count; x++)
		if (ee_local_depends(aig, window->leaves[x], member))
			return false;

	for (u32 w = 0; w < window->count; w++)
	{
		u32  signal = n + 1 + window->nodes[w];
		bool used   = false;

		for (u32 u = 0; u < aig->count && !used; u++)
			used = !member[u] && ((aig->fan[u][0] >> 1) == signal || (aig->fan[u][1] >> 1) == signal);

		for (u32 j = 0; j < aig->output_count && !used; j++)
			used = (aig->outputs[j] >> 1) == signal;

		if (used)
			window->roots[window->root_count++] = window->nodes[w];
	}

	u32  words                                 = task->words;
	u64  care[EE_LOCAL_WORDS]                  = { 0 };
	u64  value[EE_LOCAL_NODES][EE_LOCAL_WORDS] = { 0 };
	u64* obs                                   = NULL;

	if (EE_LOCAL_ODC && (window->root_count == 1 || EE_LOCAL_ODC >= 2))
	{
		u64* one = (u64*)malloc((size_t)words * sizeof(u64));

		obs = (u64*)calloc(words, sizeof(u64));

		assert(obs != NULL && one != NULL);

		for (u32 o = 0; o < window->root_count; o++)
		{
			ee_local_observable(aig, task, columns, window->roots[o], one);

			for (u32 w = 0; w < words; w++)
				obs[w] |= one[w];
		}

		free(one);
	}

	for (u32 t = 0; t < task->rows; t++)
	{
		u32 code = 0;

		for (u32 x = 0; x < window->leaf_count; x++)
			code |= ee_local_bit(columns + (size_t)window->leaves[x] * words, t) << x;

		if (obs != NULL && !ee_local_bit(obs, t))
			continue;

		care[code >> 6] |= 1ull << (code & 63);

		for (u32 o = 0; o < window->root_count; o++)
			value[o][code >> 6] |= (u64)ee_local_bit(columns + (size_t)(n + 1 + window->roots[o]) * words, t) << (code & 63);
	}

	free(obs);

	bool any = false;

	for (u32 w = 0; w < EE_LOCAL_WORDS; w++)
		any = any || care[w] != 0;

	if (!any)
		return false;

	ee_local_canon(window, care, value);

	return true;
}

static u64 ee_local_window_budget(const LocalWindow* window, u64 budget)
{
	return window->leaf_count > 6 ? budget / EE_LOCAL_WIDE_CUT : budget;
}

static bool ee_local_window_decided(const LocalWindow* window, u64 budget, LocalEntry* entry)
{
	return ee_cache_get(window->key, entry) && (entry->found > 0 || entry->budget >= ee_local_window_budget(window, budget));
}

static void ee_local_window_solve(const LocalWindow* window, u64 budget)
{
	LocalEntry entry;

	if (ee_local_window_decided(window, budget, &entry))
		return;

	budget = ee_local_window_budget(window, budget);

	u32 gates[4 * EE_LOCAL_NODES];
	u32 outs[2 * EE_LOCAL_NODES];
	u32 trial_gates[4 * EE_LOCAL_NODES];
	u32 trial_outs[2 * EE_LOCAL_NODES];
	u32 found = 0;

	for (u32 k = window->count - 1; k >= 1 && k >= window->bound; k--)
	{
		if (ee_local_synth(window->base, window->leaf_count, window->pattern_count, window->targets, window->root_count, k, budget, trial_gates, trial_outs) != 1)
			break;

		found = k;

		memcpy(gates, trial_gates, sizeof(gates));
		memcpy(outs, trial_outs, sizeof(outs));
	}

	memset(&entry, 0, sizeof(entry));

	entry.key    = window->key;
	entry.budget = (u32)budget;
	entry.found  = (u8)found;
	entry.roots  = (u8)window->root_count;

	for (u32 i = 0; i < 4 * found; i++)
		entry.gates[i] = (u8)gates[i];

	for (u32 i = 0; i < 2 * window->root_count && found > 0; i++)
		entry.outs[i] = (u8)outs[i];

	ee_cache_put(&entry);
}

static bool ee_local_entry_fits(const LocalWindow* window, const LocalEntry* entry)
{
	u32 found      = entry->found;
	u32 leaf_count = window->leaf_count;

	if (found == 0 || found >= window->count || entry->roots != window->root_count)
		return false;

	for (u32 i = 0; i < found; i++)
	{
		const u8* gate = entry->gates + 4 * i;

		if (gate[0] >= leaf_count + i || gate[1] >= leaf_count + i || gate[2] > 1 || gate[3] > 1)
			return false;
	}

	for (u32 o = 0; o < window->root_count; o++)
	{
		if (entry->outs[2 * o] >= leaf_count + found || entry->outs[2 * o + 1] > 1)
			return false;
	}

	return true;
}

static bool ee_local_window_apply(LocalAig* aig, const Task* task, const u64* columns, const LocalWindow* window, const u8* member, const LocalEntry* entry, LocalAig* saved, LocalLog log, void* user)
{
	u32 n     = aig->inputs;
	u32 found = entry->found;

	if (!ee_local_entry_fits(window, entry) || aig->count + found > EE_LOCAL_CAPACITY)
		return false;

	*saved = *aig;

	u32 first      = n + 1 + aig->count;
	u32 leaf_count = window->leaf_count;
	u32 replace[EE_LOCAL_NODES];

	for (u32 i = 0; i < found; i++)
	{
		u32 j = entry->gates[4 * i];
		u32 l = entry->gates[4 * i + 1];

		aig->fan[aig->count][0] = j < leaf_count ? ee_local_lit(window->leaves[j], entry->gates[4 * i + 2] ^ window->leaf_flip[j]) : ee_local_lit(first + (j - leaf_count), entry->gates[4 * i + 2]);
		aig->fan[aig->count][1] = l < leaf_count ? ee_local_lit(window->leaves[l], entry->gates[4 * i + 3] ^ window->leaf_flip[l]) : ee_local_lit(first + (l - leaf_count), entry->gates[4 * i + 3]);
		aig->count++;
	}

	for (u32 o = 0; o < window->root_count; o++)
	{
		u32 s   = entry->outs[2 * o];
		u32 pol = entry->outs[2 * o + 1] ^ window->root_flip[o];

		replace[o] = s < leaf_count ? ee_local_lit(window->leaves[s], pol ^ window->leaf_flip[s]) : ee_local_lit(first + (s - leaf_count), pol);
	}

	for (u32 u = 0; u < aig->count; u++)
	{
		for (u32 k = 0; k < 2; k++)
		{
			for (u32 o = 0; o < window->root_count; o++)
			{
				if ((aig->fan[u][k] >> 1) == n + 1 + window->roots[o] && (u >= saved->count || !member[u]))
				{
					aig->fan[u][k] = replace[o] ^ (aig->fan[u][k] & 1u);
					break;
				}
			}
		}
	}

	for (u32 j = 0; j < aig->output_count; j++)
	{
		for (u32 o = 0; o < window->root_count; o++)
		{
			if ((aig->outputs[j] >> 1) == n + 1 + window->roots[o])
			{
				aig->outputs[j] = replace[o] ^ (aig->outputs[j] & 1u);
				break;
			}
		}
	}

	u32  words  = task->words;
	u32  before = ee_local_cost(saved);
	bool ok     = ee_local_compact(aig) && ee_local_cost(aig) < before;

	if (ok)
	{
		u64* fresh = (u64*)malloc((size_t)EE_LOCAL_SIGNALS * words * sizeof(u64));

		assert(fresh != NULL);

		ee_local_columns(aig, task, fresh);

		for (u32 j = 0; j < aig->output_count && ok; j++)
		{
			const u64* a  = fresh + (size_t)(aig->outputs[j] >> 1) * words;
			const u64* b  = columns + (size_t)(saved->outputs[j] >> 1) * words;
			u64        fa = (aig->outputs[j] & 1u) ? ~0ull : 0;
			u64        fb = (saved->outputs[j] & 1u) ? ~0ull : 0;

			for (u32 w = 0; w < words && ok; w++)
				ok = (((a[w] ^ fa) ^ (b[w] ^ fb)) & (w + 1 == words ? task->last_mask : ~0ull)) == 0;
		}

		free(fresh);
	}

	if (!ok)
	{
		*aig = *saved;
		return false;
	}

	ee_local_say(log, user, "window of %u nodes, %u leaves, %u roots, %u patterns -> %u gates: %u -> %u", window->count, leaf_count, window->root_count, window->pattern_count, found, before, ee_local_cost(aig));

	return true;
}

typedef struct LocalBatch
{
	const LocalWindow* windows;
	u64                budget;
	clock_t            deadline;
} LocalBatch;

static void ee_local_batch_job(void* context, u32 index)
{
	const LocalBatch* batch = (const LocalBatch*)context;

	if (clock() < batch->deadline)
		ee_local_window_solve(&batch->windows[index], batch->budget);
}

static bool ee_local_optimize(LocalAig* aig, const Task* task, LocalLog log, void* user, LocalParallel parallel)
{
	u64*         columns  = (u64*)malloc((size_t)EE_LOCAL_SIGNALS * task->words * sizeof(u64));
	LocalAig*    saved    = (LocalAig*)malloc(sizeof(LocalAig));
	u8*          member   = (u8*)malloc(EE_LOCAL_CAPACITY);
	u32          limit    = EE_LOCAL_CAPACITY * EE_LOCAL_NODES;
	LocalWindow* pending  = (LocalWindow*)malloc(limit * sizeof(LocalWindow));
	clock_t      deadline = clock() + (clock_t)EE_LOCAL_SECONDS * CLOCKS_PER_SEC;
	u64          budgets[2] = { EE_LOCAL_QUICK, EE_LOCAL_DEEP };
	bool         changed  = false;
	u32          solved   = 0;
	u32          reused   = 0;
	u32          skipped  = 0;

	assert(columns != NULL && saved != NULL && member != NULL && pending != NULL);

	if (ee_local_until() != 0 && ee_local_until() < deadline)
		deadline = ee_local_until();

	ee_local_compact(aig);

	for (u32 level = 0; level < 2 && clock() < deadline; level++)
	{
		bool improved = true;

		while (improved && clock() < deadline)
		{
			u32 todo = 0;

			improved = false;

			ee_local_columns(aig, task, columns);

			for (u32 size = EE_LOCAL_NODES; size >= 3; size--)
			{
				for (u32 seed = 0; seed < aig->count; seed++)
				{
					LocalWindow window;
					LocalEntry  entry;

					if (!ee_local_window_build(aig, task, columns, seed, size, &window, member))
						continue;

					if (window.bound >= window.count)
					{
						skipped += 1;
						continue;
					}

					if (ee_local_window_decided(&window, budgets[level], &entry))
					{
						reused += 1;
						continue;
					}

					bool twin = false;

					for (u32 p = 0; p < todo && !twin; p++)
						twin = pending[p].key == window.key;

					if (!twin && todo < limit)
						pending[todo++] = window;
				}
			}

			LocalBatch batch = { pending, budgets[level], deadline };

			if (todo > 0 && parallel != NULL)
				parallel(todo, ee_local_batch_job, &batch);

			for (u32 p = 0; p < todo && parallel == NULL; p++)
				ee_local_batch_job(&batch, p);

			solved += todo;

			for (u32 size = EE_LOCAL_NODES; size >= 3; size--)
			{
				for (u32 seed = 0; seed < aig->count; seed++)
				{
					LocalWindow window;
					LocalEntry  entry;

					if (!ee_local_window_build(aig, task, columns, seed, size, &window, member))
						continue;

					if (window.bound >= window.count || !ee_cache_get(window.key, &entry) || entry.found == 0)
						continue;

					if (ee_local_window_apply(aig, task, columns, &window, member, &entry, saved, log, user))
					{
						improved = true;

						ee_local_columns(aig, task, columns);
					}
				}
			}

			changed = changed || improved;
			level   = improved && level > 0 ? 0 : level;
		}
	}

	ee_local_say(log, user, "windows: %u solved by SAT, %u answered from cache, %u skipped by bound%s", solved, reused, skipped, clock() < deadline ? "" : ", time limit reached");

	free(pending);
	free(member);
	free(columns);
	free(saved);

	return changed;
}

static bool ee_local_run(Netlist* net, const Task* task, LocalLog log, void* user, LocalParallel parallel)
{
	LocalAig* aig = (LocalAig*)malloc(sizeof(LocalAig));

	assert(aig != NULL);

	ee_local_from_net(aig, net);

	clock_t deadline = ee_local_deadline;
	clock_t now      = clock();

	if (deadline != 0 && deadline > now)
		ee_local_deadline = now + (deadline - now) / 2;

	bool ok      = ee_local_compact(aig);
	bool patched = ok && ee_local_patch(aig, task, log, user);

	ee_local_deadline = deadline;

	bool optimized = ok && ee_local_optimize(aig, task, log, user, parallel);

	if (patched || optimized)
		ee_local_to_net(net, aig);

	free(aig);

	return patched || optimized;
}

static bool ee_local_repair(Netlist* net, const Task* task, LocalLog log, void* user, u64 family, clock_t deadline)
{
	LocalAig* aig   = (LocalAig*)malloc(sizeof(LocalAig));
	clock_t   saved = ee_local_own_deadline;

	assert(aig != NULL);

	ee_local_from_net(aig, net);

	ee_local_own_deadline = deadline;

	bool patched = ee_local_compact(aig) && ee_local_patch_family(aig, task, log, user, family);

	ee_local_own_deadline = saved;

	if (patched)
		ee_local_to_net(net, aig);

	free(aig);

	return patched;
}

static bool ee_local_windows(Netlist* net, const Task* task, LocalLog log, void* user, LocalParallel parallel, clock_t deadline)
{
	LocalAig* aig   = (LocalAig*)malloc(sizeof(LocalAig));
	clock_t   saved = ee_local_own_deadline;

	assert(aig != NULL);

	ee_local_from_net(aig, net);

	ee_local_own_deadline = deadline;

	bool optimized = ee_local_compact(aig) && ee_local_optimize(aig, task, log, user, parallel);

	ee_local_own_deadline = saved;

	if (optimized)
		ee_local_to_net(net, aig);

	free(aig);

	return optimized;
}

#endif // EE_LOCAL_H
