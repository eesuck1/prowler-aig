#ifndef EE_SAT_H
#define EE_SAT_H

#include "stdlib.h"
#include "time.h"
#include "ee_nodes.h"

#define EE_SAT_UNDEF        (2u)
#define EE_SAT_NONE         (0xFFFFFFFFu)
#define EE_SAT_BINARY       (0x80000000u)
#define EE_SAT_HEADER       (2u)
#define EE_SAT_LEARNT       (1u)
#define EE_SAT_DELETED      (2u)
#define EE_SAT_CLEAR        (0u)
#define EE_SAT_SOURCE       (1u)
#define EE_SAT_REMOVABLE    (2u)
#define EE_SAT_FAILED       (3u)
#define EE_SAT_DECAY        (0.95)
#define EE_SAT_CLOCK        (256u)
#define EE_SAT_REDUCE       (2000u)
#define EE_SAT_REDUCE_STEP  (300u)
#define EE_SAT_GLUE         (2u)
#define EE_SAT_LBD_WINDOW   (50u)
#define EE_SAT_TRAIL_WINDOW (5000u)
#define EE_SAT_FORCE        (0.8)
#define EE_SAT_BLOCK        (1.4)
#define EE_SAT_BLOCK_AFTER  (10000u)

typedef struct SatList
{
	u32* items;
	u32  count;
	u32  capacity;
} SatList;

typedef struct SatWatch
{
	u32 clause;
	u32 blocker;
} SatWatch;

typedef struct SatWatches
{
	SatWatch* items;
	u32       count;
	u32       capacity;
} SatWatches;

typedef struct SatQueue
{
	u32* items;
	u32  size;
	u32  count;
	u32  next;
	u64  sum;
} SatQueue;

typedef struct SatSolver
{
	u32         vars;
	u32         room;
	u32*        arena;
	u32         arena_count;
	u32         arena_capacity;
	SatWatches* watches;
	u8*         values;
	u8*         phase;
	u8*         seen;
	u32*        level;
	u32*        reason;
	u32*        trail;
	u32         trail_count;
	u32*        limits;
	u32*        stamp;
	u32         stamp_mark;
	u32         depth;
	u32         head;
	f64*        activity;
	f64         bump;
	u32*        heap;
	u32         heap_count;
	u32*        heap_index;
	SatList     learnt;
	SatList     stack;
	SatList     clear;
	SatList     scratch;
	SatQueue    lbd_queue;
	SatQueue    trail_queue;
	u64         lbd_sum;
	u32         learnts;
	u32         reductions;
	u64         reduce_at;
	bool        unsat;
	u64         conflicts;
	clock_t     deadline;
} SatSolver;

static void ee_sat_push(SatList* list, u32 value)
{
	if (list->count == list->capacity)
	{
		list->capacity = list->capacity < 4 ? 4 : list->capacity * 2;
		list->items    = (u32*)realloc(list->items, list->capacity * sizeof(u32));

		assert(list->items != NULL);
	}

	list->items[list->count++] = value;
}

static void ee_sat_watch(SatWatches* list, u32 clause, u32 blocker)
{
	if (list->count == list->capacity)
	{
		list->capacity = list->capacity < 4 ? 4 : list->capacity * 2;
		list->items    = (SatWatch*)realloc(list->items, list->capacity * sizeof(SatWatch));

		assert(list->items != NULL);
	}

	list->items[list->count].clause  = clause;
	list->items[list->count].blocker = blocker;
	list->count                     += 1;
}

static void ee_sat_queue_init(SatQueue* queue, u32 size)
{
	queue->items = (u32*)calloc(size, sizeof(u32));
	queue->size  = size;
	queue->count = 0;
	queue->next  = 0;
	queue->sum   = 0;

	assert(queue->items != NULL);
}

static void ee_sat_queue_push(SatQueue* queue, u32 value)
{
	if (queue->count == queue->size)
		queue->sum -= queue->items[queue->next];
	else
		queue->count += 1;

	queue->sum               += value;
	queue->items[queue->next] = value;
	queue->next               = queue->next + 1 == queue->size ? 0 : queue->next + 1;
}

static void ee_sat_queue_clear(SatQueue* queue)
{
	queue->count = 0;
	queue->next  = 0;
	queue->sum   = 0;
}

static bool ee_sat_queue_full(const SatQueue* queue)
{
	return queue->count == queue->size;
}

static f64 ee_sat_queue_mean(const SatQueue* queue)
{
	return queue->count == 0 ? 0.0 : (f64)queue->sum / queue->count;
}

static u32 ee_sat_var(u32 lit)
{
	return lit >> 1;
}

static u32 ee_sat_lit(s32 external)
{
	return external > 0 ? (u32)external << 1 : ((u32)(-external) << 1) | 1u;
}

static u32 ee_sat_value(const SatSolver* solver, u32 lit)
{
	return solver->values[lit];
}

static bool ee_sat_heap_less(const SatSolver* solver, u32 a, u32 b)
{
	return solver->activity[a] > solver->activity[b];
}

static void ee_sat_heap_up(SatSolver* solver, u32 position)
{
	u32 var = solver->heap[position];

	while (position > 0)
	{
		u32 parent = (position - 1) / 2;

		if (!ee_sat_heap_less(solver, var, solver->heap[parent]))
			break;

		solver->heap[position]                     = solver->heap[parent];
		solver->heap_index[solver->heap[position]] = position;
		position                                   = parent;
	}

	solver->heap[position]  = var;
	solver->heap_index[var] = position;
}

static void ee_sat_heap_down(SatSolver* solver, u32 position)
{
	u32 var = solver->heap[position];

	for (;;)
	{
		u32 child = 2 * position + 1;

		if (child >= solver->heap_count)
			break;

		if (child + 1 < solver->heap_count && ee_sat_heap_less(solver, solver->heap[child + 1], solver->heap[child]))
			child++;

		if (!ee_sat_heap_less(solver, solver->heap[child], var))
			break;

		solver->heap[position]                     = solver->heap[child];
		solver->heap_index[solver->heap[position]] = position;
		position                                   = child;
	}

	solver->heap[position]  = var;
	solver->heap_index[var] = position;
}

static void ee_sat_heap_insert(SatSolver* solver, u32 var)
{
	if (solver->heap_index[var] != EE_SAT_NONE)
		return;

	solver->heap[solver->heap_count] = var;
	solver->heap_index[var]          = solver->heap_count;
	solver->heap_count              += 1;

	ee_sat_heap_up(solver, solver->heap_count - 1);
}

static u32 ee_sat_heap_pop(SatSolver* solver)
{
	u32 var = solver->heap[0];

	solver->heap_count     -= 1;
	solver->heap_index[var] = EE_SAT_NONE;

	if (solver->heap_count > 0)
	{
		solver->heap[0]                     = solver->heap[solver->heap_count];
		solver->heap_index[solver->heap[0]] = 0;

		ee_sat_heap_down(solver, 0);
	}

	return var;
}

static void ee_sat_reserve(SatSolver* solver, u32 vars)
{
	if (solver->room != 0 && vars <= solver->vars)
		return;

	u32 old  = solver->room == 0 ? 0 : solver->vars + 1;
	u32 size = vars + 1;

	if (size > solver->room)
	{
		u32 room = solver->room < 64 ? 64 : solver->room;

		while (room < size)
			room *= 2;

		solver->watches    = (SatWatches*)realloc(solver->watches, (size_t)2 * room * sizeof(SatWatches));
		solver->values     = (u8*)realloc(solver->values, (size_t)2 * room);
		solver->phase      = (u8*)realloc(solver->phase, room);
		solver->seen       = (u8*)realloc(solver->seen, room);
		solver->level      = (u32*)realloc(solver->level, room * sizeof(u32));
		solver->reason     = (u32*)realloc(solver->reason, room * sizeof(u32));
		solver->trail      = (u32*)realloc(solver->trail, room * sizeof(u32));
		solver->limits     = (u32*)realloc(solver->limits, (size_t)2 * room * sizeof(u32));
		solver->stamp      = (u32*)realloc(solver->stamp, (size_t)2 * room * sizeof(u32));
		solver->activity   = (f64*)realloc(solver->activity, room * sizeof(f64));
		solver->heap       = (u32*)realloc(solver->heap, room * sizeof(u32));
		solver->heap_index = (u32*)realloc(solver->heap_index, room * sizeof(u32));

		assert(solver->watches != NULL && solver->values != NULL && solver->phase != NULL && solver->seen != NULL);
		assert(solver->level != NULL && solver->reason != NULL && solver->trail != NULL && solver->limits != NULL);
		assert(solver->stamp != NULL && solver->activity != NULL && solver->heap != NULL && solver->heap_index != NULL);

		memset(solver->stamp + 2 * (size_t)solver->room, 0, (size_t)2 * (room - solver->room) * sizeof(u32));

		solver->room = room;
	}

	memset(solver->watches + 2 * (size_t)old, 0, (size_t)2 * (size - old) * sizeof(SatWatches));
	memset(solver->values + 2 * (size_t)old, EE_SAT_UNDEF, (size_t)2 * (size - old));
	memset(solver->phase + old, 0, size - old);
	memset(solver->seen + old, 0, size - old);

	for (u32 v = old; v < size; v++)
	{
		solver->level[v]      = 0;
		solver->reason[v]     = EE_SAT_NONE;
		solver->activity[v]   = 0.0;
		solver->heap_index[v] = EE_SAT_NONE;
	}

	solver->vars = vars;

	for (u32 v = old > 0 ? old : 1; v < size; v++)
		ee_sat_heap_insert(solver, v);
}

static void ee_sat_init(SatSolver* solver, u32 vars)
{
	memset(solver, 0, sizeof(*solver));

	solver->bump      = 1.0;
	solver->reduce_at = EE_SAT_REDUCE;

	ee_sat_queue_init(&solver->lbd_queue, EE_SAT_LBD_WINDOW);
	ee_sat_queue_init(&solver->trail_queue, EE_SAT_TRAIL_WINDOW);
	ee_sat_reserve(solver, vars);
}

static void ee_sat_free(SatSolver* solver)
{
	for (u32 l = 0; l < 2 * (solver->vars + 1); l++)
		free(solver->watches[l].items);

	free(solver->arena);
	free(solver->watches);
	free(solver->values);
	free(solver->phase);
	free(solver->seen);
	free(solver->level);
	free(solver->reason);
	free(solver->trail);
	free(solver->limits);
	free(solver->stamp);
	free(solver->activity);
	free(solver->heap);
	free(solver->heap_index);
	free(solver->learnt.items);
	free(solver->stack.items);
	free(solver->clear.items);
	free(solver->scratch.items);
	free(solver->lbd_queue.items);
	free(solver->trail_queue.items);

	memset(solver, 0, sizeof(*solver));
}

static u32* ee_sat_clause(const SatSolver* solver, u32 clause)
{
	return &solver->arena[clause + EE_SAT_HEADER];
}

static u32 ee_sat_clause_size(const SatSolver* solver, u32 clause)
{
	return solver->arena[clause];
}

static void ee_sat_attach(SatSolver* solver, u32 clause)
{
	const u32* c    = ee_sat_clause(solver, clause);
	u32        flag = ee_sat_clause_size(solver, clause) == 2 ? EE_SAT_BINARY : 0;

	ee_sat_watch(&solver->watches[c[0]], clause | flag, c[1]);
	ee_sat_watch(&solver->watches[c[1]], clause | flag, c[0]);
}

static u32 ee_sat_store(SatSolver* solver, const u32* lits, u32 count, u32 meta)
{
	assert(count >= 2);

	if (solver->arena_count + count + EE_SAT_HEADER > solver->arena_capacity)
	{
		while (solver->arena_count + count + EE_SAT_HEADER > solver->arena_capacity)
			solver->arena_capacity = solver->arena_capacity < 1024 ? 1024 : solver->arena_capacity * 2;

		solver->arena = (u32*)realloc(solver->arena, solver->arena_capacity * sizeof(u32));

		assert(solver->arena != NULL && solver->arena_capacity < EE_SAT_BINARY);
	}

	u32 clause = solver->arena_count;

	solver->arena[clause]     = count;
	solver->arena[clause + 1] = meta;

	memcpy(&solver->arena[clause + EE_SAT_HEADER], lits, count * sizeof(u32));

	solver->arena_count += count + EE_SAT_HEADER;

	ee_sat_attach(solver, clause);

	return clause;
}

static void ee_sat_enqueue(SatSolver* solver, u32 lit, u32 reason)
{
	u32 var = lit >> 1;

	solver->values[lit]                  = 1;
	solver->values[lit ^ 1u]             = 0;
	solver->level[var]                   = solver->depth;
	solver->reason[var]                  = reason;
	solver->trail[solver->trail_count++] = lit;
}

static void ee_sat_backtrack(SatSolver* solver, u32 level)
{
	if (solver->depth <= level)
		return;

	for (u32 i = solver->trail_count; i-- > solver->limits[level];)
	{
		u32 lit = solver->trail[i];
		u32 var = lit >> 1;

		solver->phase[var]       = (u8)((lit & 1u) ^ 1u);
		solver->values[lit]      = EE_SAT_UNDEF;
		solver->values[lit ^ 1u] = EE_SAT_UNDEF;
		solver->reason[var]      = EE_SAT_NONE;

		ee_sat_heap_insert(solver, var);
	}

	solver->trail_count = solver->limits[level];
	solver->head        = solver->trail_count;
	solver->depth       = level;
}

static void ee_sat_add(SatSolver* solver, const s32* external, u32 count)
{
	SatList* buffer = &solver->scratch;
	u32      size   = 0;

	ee_sat_backtrack(solver, 0);

	if (count > buffer->capacity)
	{
		buffer->capacity = count;
		buffer->items    = (u32*)realloc(buffer->items, buffer->capacity * sizeof(u32));

		assert(buffer->items != NULL);
	}

	u32* lits = buffer->items;

	if (solver->unsat)
		return;

	for (u32 i = 0; i < count; i++)
	{
		u32  lit       = ee_sat_lit(external[i]);
		u32  value     = ee_sat_value(solver, lit);
		bool duplicate = false;

		assert(ee_sat_var(lit) >= 1 && ee_sat_var(lit) <= solver->vars);

		if (value == 1)
			return;

		for (u32 j = 0; j < size; j++)
		{
			if (lits[j] == (lit ^ 1u))
				return;

			duplicate = duplicate || lits[j] == lit;
		}

		if (value == 0 || duplicate)
			continue;

		lits[size++] = lit;
	}

	if (size == 0)
	{
		solver->unsat = true;
		return;
	}

	if (size == 1)
	{
		ee_sat_enqueue(solver, lits[0], EE_SAT_NONE);
		return;
	}

	ee_sat_store(solver, lits, size, 0);
}

static u32 ee_sat_propagate(SatSolver* solver)
{
	u32 conflict = EE_SAT_NONE;

	while (solver->head < solver->trail_count && conflict == EE_SAT_NONE)
	{
		u32         lit    = solver->trail[solver->head++];
		u32         falsed = lit ^ 1u;
		SatWatches* list   = &solver->watches[falsed];
		SatWatch*   items  = list->items;
		u32         count  = list->count;
		u32         kept   = 0;
		u32         i      = 0;

		for (; i < count; i++)
		{
			SatWatch watch   = items[i];
			u32      blocked = solver->values[watch.blocker];

			if (blocked == 1)
			{
				items[kept++] = watch;
				continue;
			}

			if (watch.clause & EE_SAT_BINARY)
			{
				items[kept++] = watch;

				if (blocked == 0)
				{
					conflict = watch.clause & ~EE_SAT_BINARY;
					i++;
					break;
				}

				ee_sat_enqueue(solver, watch.blocker, watch.clause & ~EE_SAT_BINARY);
				continue;
			}

			u32* c = ee_sat_clause(solver, watch.clause);

			if (c[0] == falsed)
			{
				c[0] = c[1];
				c[1] = falsed;
			}

			u32 first = c[0];

			watch.blocker = first;

			if (solver->values[first] == 1)
			{
				items[kept++] = watch;
				continue;
			}

			u32  size  = ee_sat_clause_size(solver, watch.clause);
			bool moved = false;

			for (u32 k = 2; k < size; k++)
			{
				if (solver->values[c[k]] != 0)
				{
					c[1] = c[k];
					c[k] = falsed;

					ee_sat_watch(&solver->watches[c[1]], watch.clause, first);

					moved = true;
					break;
				}
			}

			if (moved)
				continue;

			items[kept++] = watch;

			if (solver->values[first] == 0)
			{
				conflict = watch.clause;
				i++;
				break;
			}

			ee_sat_enqueue(solver, first, watch.clause);
		}

		for (; i < count; i++)
			items[kept++] = items[i];

		list->count = kept;
	}

	if (conflict != EE_SAT_NONE)
		solver->head = solver->trail_count;

	return conflict;
}

static void ee_sat_bump(SatSolver* solver, u32 var)
{
	solver->activity[var] += solver->bump;

	if (solver->activity[var] > 1e100)
	{
		for (u32 v = 1; v <= solver->vars; v++)
			solver->activity[v] *= 1e-100;

		solver->bump *= 1e-100;
	}

	if (solver->heap_index[var] != EE_SAT_NONE)
		ee_sat_heap_up(solver, solver->heap_index[var]);
}

static u32 ee_sat_lbd(SatSolver* solver, const u32* lits, u32 count)
{
	u32 lbd = 0;

	solver->stamp_mark += 1;

	if (solver->stamp_mark == 0)
	{
		memset(solver->stamp, 0, (size_t)2 * solver->room * sizeof(u32));
		solver->stamp_mark = 1;
	}

	for (u32 i = 0; i < count; i++)
	{
		u32 level = solver->level[lits[i] >> 1];

		if (solver->stamp[level] == solver->stamp_mark)
			continue;

		solver->stamp[level] = solver->stamp_mark;
		lbd                 += 1;
	}

	return lbd;
}

static u32 ee_sat_abstract(const SatSolver* solver, u32 var)
{
	return 1u << (solver->level[var] & 31u);
}

static bool ee_sat_redundant(SatSolver* solver, u32 lit, u32 abstract)
{
	SatList* stack = &solver->stack;
	u32      var   = lit >> 1;
	u32      k     = 0;

	assert(solver->reason[var] != EE_SAT_NONE);

	stack->count = 0;

	for (;;)
	{
		u32        reason = solver->reason[var];
		const u32* c      = ee_sat_clause(solver, reason);
		u32        size   = ee_sat_clause_size(solver, reason);

		if (k < size)
		{
			u32 next  = c[k] >> 1;
			u8  state = solver->seen[next];

			k++;

			if (next == var || solver->level[next] == 0 || state == EE_SAT_SOURCE || state == EE_SAT_REMOVABLE)
				continue;

			if (state == EE_SAT_FAILED || solver->reason[next] == EE_SAT_NONE || (ee_sat_abstract(solver, next) & abstract) == 0)
			{
				ee_sat_push(stack, 0);
				ee_sat_push(stack, var);

				for (u32 i = 1; i < stack->count; i += 2)
				{
					u32 failed = stack->items[i];

					if (solver->seen[failed] == EE_SAT_CLEAR)
					{
						solver->seen[failed] = EE_SAT_FAILED;

						ee_sat_push(&solver->clear, failed);
					}
				}

				return false;
			}

			ee_sat_push(stack, k);
			ee_sat_push(stack, var);

			var = next;
			k   = 0;

			continue;
		}

		if (solver->seen[var] == EE_SAT_CLEAR)
		{
			solver->seen[var] = EE_SAT_REMOVABLE;

			ee_sat_push(&solver->clear, var);
		}

		if (stack->count == 0)
			return true;

		var            = stack->items[stack->count - 1];
		k              = stack->items[stack->count - 2];
		stack->count  -= 2;
	}
}

static void ee_sat_refresh(SatSolver* solver, u32 clause)
{
	u32* meta = &solver->arena[clause + 1];

	if ((*meta & EE_SAT_LEARNT) == 0 || (*meta >> 2) <= EE_SAT_GLUE)
		return;

	u32 lbd = ee_sat_lbd(solver, ee_sat_clause(solver, clause), ee_sat_clause_size(solver, clause));

	if (lbd < (*meta >> 2))
		*meta = (lbd << 2) | (*meta & 3u);
}

static u32 ee_sat_analyze(SatSolver* solver, u32 conflict, u32* lbd)
{
	SatList* learnt = &solver->learnt;
	u32      paths  = 0;
	u32      lit    = EE_SAT_NONE;
	u32      index  = solver->trail_count;

	learnt->count       = 0;
	solver->clear.count = 0;

	ee_sat_push(learnt, 0);

	do
	{
		const u32* c    = ee_sat_clause(solver, conflict);
		u32        size = ee_sat_clause_size(solver, conflict);

		ee_sat_refresh(solver, conflict);

		for (u32 k = 0; k < size; k++)
		{
			u32 q   = c[k];
			u32 var = q >> 1;

			if ((lit != EE_SAT_NONE && var == (lit >> 1)) || solver->seen[var] || solver->level[var] == 0)
				continue;

			solver->seen[var] = EE_SAT_SOURCE;

			ee_sat_bump(solver, var);

			if (solver->level[var] >= solver->depth)
				paths++;
			else
				ee_sat_push(learnt, q);
		}

		do
			index--;
		while (!solver->seen[solver->trail[index] >> 1]);

		lit      = solver->trail[index];
		conflict = solver->reason[lit >> 1];

		solver->seen[lit >> 1] = EE_SAT_CLEAR;
		paths--;
	}
	while (paths > 0);

	learnt->items[0] = lit ^ 1u;

	u32 abstract = 0;

	for (u32 i = 1; i < learnt->count; i++)
	{
		u32 var = learnt->items[i] >> 1;

		abstract |= ee_sat_abstract(solver, var);

		ee_sat_push(&solver->clear, var);
	}

	u32 kept = 1;

	for (u32 i = 1; i < learnt->count; i++)
	{
		u32 var = learnt->items[i] >> 1;

		if (solver->reason[var] == EE_SAT_NONE || !ee_sat_redundant(solver, learnt->items[i], abstract))
			learnt->items[kept++] = learnt->items[i];
	}

	learnt->count = kept;

	for (u32 i = 0; i < solver->clear.count; i++)
		solver->seen[solver->clear.items[i]] = EE_SAT_CLEAR;

	u32 back = 0;

	for (u32 i = 1; i < learnt->count; i++)
	{
		u32 level = solver->level[learnt->items[i] >> 1];

		if (level > back)
		{
			u32 swap = learnt->items[1];

			back             = level;
			learnt->items[1] = learnt->items[i];
			learnt->items[i] = swap;
		}
	}

	*lbd = ee_sat_lbd(solver, learnt->items, learnt->count);

	return back;
}

static int ee_sat_order(const void* a, const void* b)
{
	u64 x = *(const u64*)a;
	u64 y = *(const u64*)b;

	return x < y ? 1 : x > y ? -1 : 0;
}

static bool ee_sat_locked(const SatSolver* solver, u32 clause)
{
	u32 first = ee_sat_clause(solver, clause)[0];

	return solver->values[first] == 1 && solver->reason[first >> 1] == clause;
}

static void ee_sat_reduce(SatSolver* solver)
{
	u64* order = (u64*)malloc((size_t)(solver->learnts + 1) * sizeof(u64));
	u32  count = 0;

	assert(order != NULL);

	for (u32 c = 0; c < solver->arena_count; c += EE_SAT_HEADER + solver->arena[c])
	{
		u32 meta = solver->arena[c + 1];

		if ((meta & EE_SAT_LEARNT) == 0 || (meta >> 2) <= EE_SAT_GLUE || ee_sat_locked(solver, c))
			continue;

		u64 size = solver->arena[c] < 0xFFFFu ? solver->arena[c] : 0xFFFFu;

		assert(count < solver->learnts + 1);

		order[count++] = ((u64)(meta >> 2) << 48) | (size << 32) | c;
	}

	qsort(order, count, sizeof(u64), ee_sat_order);

	u32 remove = solver->learnts / 2 < count ? solver->learnts / 2 : count;

	for (u32 i = 0; i < remove; i++)
		solver->arena[(u32)order[i] + 1] |= EE_SAT_DELETED;

	free(order);

	u32* fresh    = (u32*)malloc((size_t)solver->arena_capacity * sizeof(u32));
	u32  position = 0;

	assert(fresh != NULL);

	for (u32 c = 0; c < solver->arena_count;)
	{
		u32 size = solver->arena[c];
		u32 meta = solver->arena[c + 1];

		if (meta & EE_SAT_DELETED)
		{
			solver->arena[c + 1] = EE_SAT_NONE;
			solver->learnts     -= 1;
		}
		else
		{
			memcpy(fresh + position, solver->arena + c, (EE_SAT_HEADER + size) * sizeof(u32));

			solver->arena[c + 1]  = position;
			position             += EE_SAT_HEADER + size;
		}

		c += EE_SAT_HEADER + size;
	}

	for (u32 l = 2; l < 2 * (solver->vars + 1); l++)
	{
		SatWatches* list = &solver->watches[l];
		u32         kept = 0;

		for (u32 i = 0; i < list->count; i++)
		{
			SatWatch watch  = list->items[i];
			u32      clause = watch.clause & ~EE_SAT_BINARY;
			u32      moved  = solver->arena[clause + 1];

			if (moved == EE_SAT_NONE)
				continue;

			watch.clause         = moved | (watch.clause & EE_SAT_BINARY);
			list->items[kept++]  = watch;
		}

		list->count = kept;
	}

	for (u32 i = 0; i < solver->trail_count; i++)
	{
		u32 var = solver->trail[i] >> 1;

		if (solver->reason[var] == EE_SAT_NONE)
			continue;

		assert(solver->arena[solver->reason[var] + 1] != EE_SAT_NONE);

		solver->reason[var] = solver->arena[solver->reason[var] + 1];
	}

	free(solver->arena);

	solver->arena        = fresh;
	solver->arena_count  = position;
	solver->reductions  += 1;
	solver->reduce_at    = solver->conflicts + EE_SAT_REDUCE + (u64)EE_SAT_REDUCE_STEP * solver->reductions;
}

static void ee_sat_learn(SatSolver* solver, u32 lbd)
{
	SatList* learnt = &solver->learnt;

	if (learnt->count == 1)
	{
		ee_sat_enqueue(solver, learnt->items[0], EE_SAT_NONE);
		return;
	}

	u32 clause = ee_sat_store(solver, learnt->items, learnt->count, (lbd << 2) | EE_SAT_LEARNT);

	solver->learnts += 1;

	ee_sat_enqueue(solver, learnt->items[0], clause);
}

static s32 ee_sat_solve_under(SatSolver* solver, u64 budget, const s32* assumptions, u32 assumption_count)
{
	u64 limit = solver->conflicts + budget;

	ee_sat_backtrack(solver, 0);

	if (solver->unsat)
		return 0;

	assert(assumption_count <= solver->vars);

	ee_sat_queue_clear(&solver->lbd_queue);
	ee_sat_queue_clear(&solver->trail_queue);

	for (;;)
	{
		u32 conflict = ee_sat_propagate(solver);

		if (conflict != EE_SAT_NONE)
		{
			solver->conflicts += 1;

			if (solver->depth == 0)
			{
				solver->unsat = true;
				return 0;
			}

			u32 lbd  = 0;
			u32 back = ee_sat_analyze(solver, conflict, &lbd);

			ee_sat_queue_push(&solver->trail_queue, solver->trail_count);

			if (solver->conflicts > EE_SAT_BLOCK_AFTER && ee_sat_queue_full(&solver->lbd_queue) && solver->trail_count > EE_SAT_BLOCK * ee_sat_queue_mean(&solver->trail_queue))
				ee_sat_queue_clear(&solver->lbd_queue);

			ee_sat_queue_push(&solver->lbd_queue, lbd);

			solver->lbd_sum += lbd;

			ee_sat_backtrack(solver, back);
			ee_sat_learn(solver, lbd);

			solver->bump /= EE_SAT_DECAY;

			bool late = solver->deadline != 0 && solver->conflicts % EE_SAT_CLOCK == 0 && clock() >= solver->deadline;

			if (solver->conflicts >= limit || late)
			{
				ee_sat_backtrack(solver, 0);
				return -1;
			}

			continue;
		}

		if (ee_sat_queue_full(&solver->lbd_queue) && ee_sat_queue_mean(&solver->lbd_queue) * EE_SAT_FORCE > (f64)solver->lbd_sum / solver->conflicts)
		{
			ee_sat_queue_clear(&solver->lbd_queue);
			ee_sat_backtrack(solver, 0);
			continue;
		}

		if (solver->conflicts >= solver->reduce_at)
			ee_sat_reduce(solver);

		u32 decision = EE_SAT_NONE;

		while (solver->depth < assumption_count && decision == EE_SAT_NONE)
		{
			u32 lit   = ee_sat_lit(assumptions[solver->depth]);
			u32 value = ee_sat_value(solver, lit);

			assert(ee_sat_var(lit) >= 1 && ee_sat_var(lit) <= solver->vars);

			if (value == 0)
			{
				ee_sat_backtrack(solver, 0);
				return 0;
			}

			solver->limits[solver->depth] = solver->trail_count;
			solver->depth                += 1;

			if (value == EE_SAT_UNDEF)
				decision = lit;
		}

		if (decision == EE_SAT_NONE)
		{
			while (solver->heap_count > 0)
			{
				u32 top = ee_sat_heap_pop(solver);

				if (solver->values[2 * top] == EE_SAT_UNDEF)
				{
					decision = (top << 1) | (solver->phase[top] ? 0u : 1u);
					break;
				}
			}

			if (decision == EE_SAT_NONE)
				return 1;

			solver->limits[solver->depth] = solver->trail_count;
			solver->depth                += 1;
		}

		ee_sat_enqueue(solver, decision, EE_SAT_NONE);
	}
}

static s32 ee_sat_solve(SatSolver* solver, u64 budget)
{
	return ee_sat_solve_under(solver, budget, NULL, 0);
}

static bool ee_sat_model(const SatSolver* solver, u32 var)
{
	return solver->values[2 * var] == 1;
}

#endif // EE_SAT_H
