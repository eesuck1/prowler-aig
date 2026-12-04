#ifndef EE_DASHBOARD_H
#define EE_DASHBOARD_H

#include "stdio.h"
#include "stdarg.h"
#include "math.h"
#include "ee_nodes.h"
#include "ee_library.h"
#include "ee_store.h"
#include "raylib.h"

#pragma comment(lib, "raylib.lib")
#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")

#define EE_DASH_POINTS      (2048)
#define EE_DASH_SERIES      (32)
#define EE_DASH_TILES       (96)
#define EE_DASH_EVENTS      (12)
#define EE_DASH_MIGRATIONS  (512)
#define EE_DASH_DRAW_NODES  (48)
#define EE_FAMILY_COUNT     (6)

typedef enum Stage
{
	EE_STAGE_IDLE,
	EE_STAGE_MODULE,
	EE_STAGE_GATE,
	EE_STAGE_SAT,
	EE_STAGE_MINE,
	EE_STAGE_BODY,
	EE_STAGE_REWRITE,
	EE_STAGE_PRUNE,
	EE_STAGE_DONE,
	EE_STAGE_COUNT
} Stage;

typedef enum Chart
{
	EE_CHART_ACCURACY,
	EE_CHART_COST,
	EE_CHART_BODY
} Chart;

typedef struct DashPoint
{
	u64 generation;
	u32 correct;
	u32 cost;
	u32 total;
} DashPoint;

typedef struct DashSeries
{
	char      label[24];
	u32       group;
	u32       lineage;
	u32       total;
	u32       count;
	DashPoint current;
	DashPoint points[EE_DASH_POINTS];
} DashSeries;

typedef struct DashTile
{
	char name[24];
	u32  level;
	u32  cost;
	u32  old_cost;
	u32  input_bits;
	u32  output_bits;
	u32  uses;
	bool fresh;
	bool optimized;
	bool pruned;
} DashTile;

typedef struct Dashboard
{
	CRITICAL_SECTION lock;
	char             task[24];
	u32              round;
	u32              rounds;
	Stage            stage;
	Chart            chart;
	u64              stage_generations;
	f64              started;
	f64              stage_started;
	bool             finished;
	bool             has_library;
	u32              series_count;
	DashSeries       series[EE_DASH_SERIES];
	u32              migration_count;
	u64              migrations[EE_DASH_MIGRATIONS];
	u32              lineages;
	u32              tile_count;
	DashTile         tiles[EE_DASH_TILES];
	u32              event_count;
	char             events[EE_DASH_EVENTS][128];
	volatile LONG    skip;
	bool             family_seen[EE_DASH_SERIES];
	u16              family_blocks[EE_DASH_SERIES][EE_FAMILY_COUNT];
} Dashboard;

static Dashboard ee_dash;

static const char* ee_family_names[EE_FAMILY_COUNT] = { "other", "TREE", "LAYER", "CHAIN", "MUXTREE", "COUNT" };

static u8 ee_dash_family(const char* name)
{
	if (strncmp(name, "TREE_", 5) == 0 || (strncmp(name, "R_AND", 5) == 0 && name[5] >= '3') || (strncmp(name, "R_OR", 4) == 0 && name[4] >= '3'))
		return 1;

	if (strncmp(name, "LAYER_", 6) == 0)
		return 2;

	if (strncmp(name, "CHAIN_", 6) == 0)
		return 3;

	if (strncmp(name, "MUXTREE_", 8) == 0)
		return 4;

	if (strncmp(name, "COUNT_", 6) == 0)
		return 5;

	return 0;
}

static bool ee_dash_counting(void)
{
	return ee_dash.stage == EE_STAGE_MODULE;
}

static void ee_dash_families(u32 run, const Netlist* net, const Library* library)
{
	u16 blocks[EE_FAMILY_COUNT] = { 0 };

	if (run >= EE_DASH_SERIES)
		return;

	for (u32 i = 0; i < net->node_count; i++)
		blocks[ee_dash_family(library->modules[net->nodes[i].function].name)]++;

	EnterCriticalSection(&ee_dash.lock);

	if (ee_dash.stage == EE_STAGE_MODULE)
	{
		ee_dash.family_seen[run] = true;

		memcpy(ee_dash.family_blocks[run], blocks, sizeof(blocks));
	}

	LeaveCriticalSection(&ee_dash.lock);
}

static bool ee_dash_skipping(void)
{
	return InterlockedCompareExchange(&ee_dash.skip, 0, 0) != 0;
}

static void ee_dash_skip_clear(void)
{
	InterlockedExchange(&ee_dash.skip, 0);
}

typedef struct DashModule
{
	char    name[24];
	u32     level;
	u32     cost;
	u32     input_count;
	u8      input_widths[EE_NET_MAX_INPUTS];
	u32     output_count;
	u8      output_widths[EE_MAX_PORTS];
	bool    used;
	u8      family;
	Netlist body;
} DashModule;

typedef struct DashFinal
{
	bool         ready;
	bool         show;
	char         title[128];
	const char** input_names;
	const char** output_names;
	u32          module_count;
	DashModule   modules[EE_MAX_MODULES];
	Netlist      best;
} DashFinal;

static DashFinal ee_final;

typedef struct DashLive
{
	bool         valid;
	u32          run;
	u32          correct;
	u32          total;
	u32          cost;
	const char** input_names;
	const char** output_names;
	DashModule   modules[EE_MAX_MODULES];
	Netlist      net;
} DashLive;

static DashLive ee_live;

static void ee_dash_copy_modules(DashModule* modules, const Library* library)
{
	for (u32 i = 0; i < library->count; i++)
	{
		const Module* source = &library->modules[i];
		DashModule*   module = &modules[i];

		snprintf(module->name, sizeof(module->name), "%s", source->name);

		module->level        = source->level;
		module->cost         = source->cost;
		module->input_count  = source->input_count;
		module->output_count = source->output_count;
		module->used         = false;
		module->family       = ee_dash_family(source->name);
		module->body         = source->body;

		memcpy(module->input_widths, source->input_widths, sizeof(module->input_widths));
		memcpy(module->output_widths, source->output_widths, sizeof(module->output_widths));
	}
}

static void ee_dash_live_begin(const Library* library, const char** input_names, const char** output_names)
{
	EnterCriticalSection(&ee_dash.lock);

	ee_dash_copy_modules(ee_live.modules, library);

	ee_live.valid        = false;
	ee_live.input_names  = input_names;
	ee_live.output_names = output_names;

	LeaveCriticalSection(&ee_dash.lock);
}

static bool ee_live_beats(u32 correct, u32 cost)
{
	return !ee_live.valid || correct > ee_live.correct || (correct == ee_live.correct && cost < ee_live.cost);
}

static bool ee_dash_live_better(u32 correct, u32 cost)
{
	EnterCriticalSection(&ee_dash.lock);

	bool better = ee_live_beats(correct, cost);

	LeaveCriticalSection(&ee_dash.lock);

	return better;
}

static void ee_dash_live_set(u32 run, const Netlist* net, u32 correct, u32 total, u32 cost)
{
	EnterCriticalSection(&ee_dash.lock);

	if (ee_live_beats(correct, cost))
	{
		ee_live.valid   = true;
		ee_live.run     = run;
		ee_live.correct = correct;
		ee_live.total   = total;
		ee_live.cost    = cost;
		ee_live.net     = *net;
	}

	LeaveCriticalSection(&ee_dash.lock);
}

static const char* ee_stage_names[EE_STAGE_COUNT] = { "idle", "modules", "gates", "sat", "mine", "bodies", "rewrite", "prune", "done" };

static f64 ee_dash_clock(void)
{
	return (f64)GetTickCount64() / 1000.0;
}

static void ee_dash_init(u32 rounds)
{
	memset(&ee_dash, 0, sizeof(ee_dash));
	InitializeCriticalSection(&ee_dash.lock);

	ee_dash.rounds  = rounds;
	ee_dash.started = ee_dash_clock();
}

static void ee_dash_event(const char* format, ...)
{
	char    text[128];
	va_list args;

	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);

	EnterCriticalSection(&ee_dash.lock);

	for (u32 i = EE_DASH_EVENTS - 1; i > 0; i--)
		memcpy(ee_dash.events[i], ee_dash.events[i - 1], sizeof(ee_dash.events[i]));

	snprintf(ee_dash.events[0], sizeof(ee_dash.events[0]), "r%u %-8s %s", ee_dash.round, ee_stage_names[ee_dash.stage], text);

	if (ee_dash.event_count < EE_DASH_EVENTS)
		ee_dash.event_count++;

	LeaveCriticalSection(&ee_dash.lock);
}

static void ee_dash_round(const char* task, u32 round)
{
	EnterCriticalSection(&ee_dash.lock);

	snprintf(ee_dash.task, sizeof(ee_dash.task), "%s", task);

	ee_dash.round         = round;
	ee_dash.stage_started = ee_dash_clock();

	u32 kept = 0;

	for (u32 i = 0; i < ee_dash.tile_count; i++)
	{
		if (ee_dash.tiles[i].pruned)
			continue;

		ee_dash.tiles[kept]           = ee_dash.tiles[i];
		ee_dash.tiles[kept].fresh     = false;
		ee_dash.tiles[kept].optimized = false;
		kept++;
	}

	ee_dash.tile_count = kept;

	LeaveCriticalSection(&ee_dash.lock);
}

static void ee_dash_stage(Stage stage)
{
	EnterCriticalSection(&ee_dash.lock);

	ee_dash.stage         = stage;
	ee_dash.stage_started = ee_dash_clock();

	if (stage == EE_STAGE_MODULE)
	{
		memset(ee_dash.family_seen, 0, sizeof(ee_dash.family_seen));
		memset(ee_dash.family_blocks, 0, sizeof(ee_dash.family_blocks));
	}

	if (stage == EE_STAGE_DONE)
		ee_dash.finished = true;

	LeaveCriticalSection(&ee_dash.lock);
}

static void ee_dash_begin(Chart chart, u32 series_count, u64 generations)
{
	EnterCriticalSection(&ee_dash.lock);

	assert(series_count <= EE_DASH_SERIES);

	ee_dash.chart             = chart;
	ee_dash.series_count      = series_count;
	ee_dash.stage_generations = generations;
	ee_dash.migration_count   = 0;
	ee_dash.lineages          = series_count;

	for (u32 i = 0; i < series_count; i++)
	{
		DashSeries* series = &ee_dash.series[i];

		snprintf(series->label, sizeof(series->label), "run %u", i);

		series->group   = 0;
		series->lineage = i;
		series->total   = 0;
		series->count   = 0;

		memset(&series->current, 0, sizeof(series->current));
	}

	LeaveCriticalSection(&ee_dash.lock);
}

static void ee_dash_label(u32 index, const char* label, u32 group)
{
	EnterCriticalSection(&ee_dash.lock);

	snprintf(ee_dash.series[index].label, sizeof(ee_dash.series[index].label), "%s", label);

	ee_dash.series[index].group = group;

	LeaveCriticalSection(&ee_dash.lock);
}

static void ee_dash_point(u32 index, u64 generation, u32 correct, u32 total, u32 cost, bool append)
{
	DashSeries* series = &ee_dash.series[index];
	DashPoint   point  = { generation, correct, cost, total };

	EnterCriticalSection(&ee_dash.lock);

	series->current = point;
	series->total   = total;

	if (append)
	{
		if (series->count == EE_DASH_POINTS)
		{
			for (u32 i = 0; i < EE_DASH_POINTS / 2; i++)
				series->points[i] = series->points[2 * i];

			series->count = EE_DASH_POINTS / 2;
		}

		series->points[series->count++] = point;
	}

	LeaveCriticalSection(&ee_dash.lock);
}

static void ee_dash_migration(u64 generation, const u32* lineage, u32 count)
{
	EnterCriticalSection(&ee_dash.lock);

	if (ee_dash.migration_count < EE_DASH_MIGRATIONS)
		ee_dash.migrations[ee_dash.migration_count++] = generation;

	u32 distinct = 0;

	for (u32 i = 0; i < count; i++)
	{
		ee_dash.series[i].lineage = lineage[i];

		bool seen = false;

		for (u32 j = 0; j < i; j++)
			seen = seen || lineage[j] == lineage[i];

		distinct += seen ? 0 : 1;
	}

	ee_dash.lineages = distinct;

	LeaveCriticalSection(&ee_dash.lock);
}

static void ee_dash_library(const Library* library, const u32* uses)
{
	DashTile tiles[EE_DASH_TILES];
	u32      count = 0;

	EnterCriticalSection(&ee_dash.lock);

	for (u32 i = 0; i < library->count && count < EE_DASH_TILES; i++)
	{
		const Module* module = &library->modules[i];
		DashTile*     tile   = &tiles[count++];
		const DashTile* old  = NULL;

		for (u32 t = 0; t < ee_dash.tile_count; t++)
			if (strcmp(ee_dash.tiles[t].name, module->name) == 0 && !ee_dash.tiles[t].pruned)
				old = &ee_dash.tiles[t];

		memset(tile, 0, sizeof(*tile));
		snprintf(tile->name, sizeof(tile->name), "%s", module->name);

		tile->level       = module->level;
		tile->cost        = module->cost;
		tile->input_bits  = module->input_bits;
		tile->output_bits = module->output_bits;
		tile->uses        = uses != NULL ? uses[i] : old != NULL ? old->uses : 0;
		tile->fresh       = old != NULL ? old->fresh : ee_dash.has_library && i > 0;
		tile->optimized   = old != NULL && old->optimized;
		tile->old_cost    = old != NULL ? old->old_cost : 0;
	}

	for (u32 t = 0; t < ee_dash.tile_count && count < EE_DASH_TILES; t++)
	{
		bool present = false;

		for (u32 i = 0; i < count; i++)
			present = present || strcmp(tiles[i].name, ee_dash.tiles[t].name) == 0;

		if (present)
			continue;

		tiles[count]        = ee_dash.tiles[t];
		tiles[count].pruned = true;
		count++;
	}

	memcpy(ee_dash.tiles, tiles, count * sizeof(DashTile));

	ee_dash.tile_count  = count;
	ee_dash.has_library = true;

	LeaveCriticalSection(&ee_dash.lock);
}

static void ee_dash_optimized(const char* name, u32 old_cost, u32 new_cost)
{
	EnterCriticalSection(&ee_dash.lock);

	for (u32 t = 0; t < ee_dash.tile_count; t++)
	{
		DashTile* tile = &ee_dash.tiles[t];

		if (strcmp(tile->name, name) != 0)
			continue;

		tile->optimized = true;
		tile->old_cost  = old_cost;
		tile->cost      = new_cost;
	}

	LeaveCriticalSection(&ee_dash.lock);
}

static const Color ee_ink     = { 34, 34, 34, 255 };
static const Color ee_muted   = { 120, 120, 120, 255 };
static const Color ee_faint   = { 226, 230, 234, 255 };
static const Color ee_grid    = { 238, 238, 238, 255 };
static const Color ee_paper   = { 252, 252, 251, 255 };
static const Color ee_accent  = { 31, 78, 140, 255 };
static const Color ee_other   = { 176, 186, 196, 255 };
static const Color ee_good    = { 46, 125, 50, 255 };
static const Color ee_tile    = { 238, 243, 249, 255 };
static const Color ee_dead    = { 244, 244, 244, 255 };
static const Color ee_family_line[EE_FAMILY_COUNT] = { { 31, 78, 140, 255 }, { 0, 121, 107, 255 }, { 123, 31, 162, 255 }, { 150, 110, 0, 255 }, { 173, 20, 87, 255 }, { 85, 110, 20, 255 } };
static const Color ee_family_fill[EE_FAMILY_COUNT] = { { 219, 232, 248, 255 }, { 208, 238, 233, 255 }, { 236, 222, 245, 255 }, { 247, 238, 200, 255 }, { 248, 220, 232, 255 }, { 230, 238, 208, 255 } };

static const Color ee_groups[3] =
{
	{ 31, 78, 140, 255 },
	{ 224, 123, 0, 255 },
	{ 42, 157, 143, 255 }
};

static Font ee_font;
static bool ee_font_loaded;

static void ee_text(const char* text, f32 x, f32 y, f32 size, Color color)
{
	DrawTextEx(ee_font, text, (Vector2){ x, y }, size, 0.5f, color);
}

static f32 ee_text_width(const char* text, f32 size)
{
	return MeasureTextEx(ee_font, text, size, 0.5f).x;
}

static f64 ee_nice_step(f64 range)
{
	f64 raw  = range / 5.0;
	f64 base = 1.0;

	while (base * 10.0 <= raw)
		base *= 10.0;

	while (base > raw)
		base /= 10.0;

	if (raw / base >= 5.0)
		return base * 5.0;

	if (raw / base >= 2.0)
		return base * 2.0;

	return base;
}

static void ee_format_generation(char* out, size_t size, f64 value)
{
	if (value >= 1e6)
		snprintf(out, size, "%.1fM", value / 1e6);
	else if (value >= 1e3)
		snprintf(out, size, "%.0fk", value / 1e3);
	else
		snprintf(out, size, "%.0f", value);
}

static bool ee_point_shown(Chart chart, DashPoint point)
{
	return chart == EE_CHART_ACCURACY || (point.total > 0 && point.correct == point.total);
}

static f64 ee_point_value(Chart chart, DashPoint point)
{
	if (chart == EE_CHART_ACCURACY)
		return point.total > 0 ? 100.0 * point.correct / point.total : 0.0;

	return (f64)point.cost;
}

static s32 ee_dash_best(void)
{
	s32 best = -1;

	for (u32 i = 0; i < ee_dash.series_count; i++)
	{
		const DashSeries* series = &ee_dash.series[i];

		if (series->total == 0)
			continue;

		if (best < 0)
		{
			best = (s32)i;
			continue;
		}

		const DashPoint* a = &series->current;
		const DashPoint* b = &ee_dash.series[best].current;

		if (a->correct > b->correct || (a->correct == b->correct && a->cost < b->cost))
			best = (s32)i;
	}

	return best;
}

#ifndef EE_DASH_WINDOW
#define EE_DASH_WINDOW (1000000.0)
#endif

static u64 ee_series_generation(const DashSeries* series, u32 k)
{
	return k < series->count ? series->points[k].generation : series->current.generation;
}

static bool ee_point_in_window(const DashSeries* series, u32 k, f64 x_min)
{
	return (f64)ee_series_generation(series, k) >= x_min || (k < series->count && (f64)ee_series_generation(series, k + 1) > x_min);
}

static Color ee_series_color(u32 index, s32 best)
{
	if (ee_dash.chart == EE_CHART_BODY)
		return ee_groups[ee_dash.series[index].group % 3];

	return (s32)index == best ? ee_accent : ee_other;
}

static void ee_draw_chart(Rectangle area)
{
	Chart chart  = ee_dash.chart;
	f64   x_max  = 1.0;
	f64   x_min  = 0.0;
	f64   y_min  = 1e30;
	f64   y_max  = -1e30;
	s32   best   = ee_dash_best();
	const char* title = chart == EE_CHART_ACCURACY ? "correct bits, %" : chart == EE_CHART_COST ? "cost of solved circuits, " EE_COST_UNIT : "body cost per attempt, " EE_COST_UNIT;

	ee_text(title, area.x, area.y, 18, ee_ink);

	Rectangle plot = { area.x + 60, area.y + 30, area.width - 80, area.height - 60 };

	for (u32 i = 0; i < ee_dash.series_count; i++)
		if (ee_dash.series[i].total > 0 && (f64)ee_dash.series[i].current.generation > x_max)
			x_max = (f64)ee_dash.series[i].current.generation;

	x_min = x_max > EE_DASH_WINDOW ? x_max - EE_DASH_WINDOW : 0.0;

	f64 x_span = x_max - x_min;

	for (u32 i = 0; i < ee_dash.series_count; i++)
	{
		const DashSeries* series = &ee_dash.series[i];

		if (series->total == 0)
			continue;

		for (u32 k = 0; k <= series->count; k++)
		{
			DashPoint point = k < series->count ? series->points[k] : series->current;

			if (!ee_point_shown(chart, point) || !ee_point_in_window(series, k, x_min))
				continue;

			f64 value = ee_point_value(chart, point);

			y_min = value < y_min ? value : y_min;
			y_max = value > y_max ? value : y_max;
		}
	}

	if (y_min > y_max)
	{
		ee_text(chart == EE_CHART_ACCURACY ? "waiting for data" : "no solved circuits yet", plot.x + plot.width / 2 - 90, plot.y + plot.height / 2, 18, ee_muted);
		return;
	}

	if (chart == EE_CHART_ACCURACY)
	{
		y_max = 100.0;
		y_min = y_min - 2.0;
	}
	else
	{
		y_min -= 2.0;
		y_max += 2.0;
	}

	if (y_max - y_min < 1.0)
		y_max = y_min + 1.0;

	f64  x_step = ee_nice_step(x_span);
	f64  y_step = ee_nice_step(y_max - y_min);
	char label[32];

	for (f64 y = ceil(y_min / y_step) * y_step; y <= y_max + 1e-9; y += y_step)
	{
		f32 py = plot.y + plot.height - (f32)((y - y_min) / (y_max - y_min)) * plot.height;

		DrawLineEx((Vector2){ plot.x, py }, (Vector2){ plot.x + plot.width, py }, 1.0f, ee_grid);
		snprintf(label, sizeof(label), "%g", y);
		ee_text(label, plot.x - 8 - ee_text_width(label, 14), py - 7, 14, ee_muted);
	}

	for (f64 x = ceil(x_min / x_step) * x_step; x <= x_max + 1e-9; x += x_step)
	{
		f32 px = plot.x + (f32)((x - x_min) / x_span) * plot.width;

		DrawLineEx((Vector2){ px, plot.y }, (Vector2){ px, plot.y + plot.height }, 1.0f, ee_grid);
		ee_format_generation(label, sizeof(label), x);
		ee_text(label, px - ee_text_width(label, 14) / 2, plot.y + plot.height + 6, 14, ee_muted);
	}

	for (u32 m = 0; m < ee_dash.migration_count; m++)
	{
		if ((f64)ee_dash.migrations[m] < x_min)
			continue;

		f32 px = plot.x + (f32)(((f64)ee_dash.migrations[m] - x_min) / x_span) * plot.width;

		for (f32 y = plot.y; y < plot.y + plot.height; y += 8)
			DrawLineEx((Vector2){ px, y }, (Vector2){ px, y + 4 }, 1.0f, (Color){ 224, 123, 0, 140 });
	}

	DrawLineEx((Vector2){ plot.x, plot.y + plot.height }, (Vector2){ plot.x + plot.width, plot.y + plot.height }, 1.0f, ee_muted);
	DrawLineEx((Vector2){ plot.x, plot.y }, (Vector2){ plot.x, plot.y + plot.height }, 1.0f, ee_muted);

	for (u32 pass = 0; pass < 2; pass++)
	{
		for (u32 i = 0; i < ee_dash.series_count; i++)
		{
			const DashSeries* series = &ee_dash.series[i];
			bool              top    = chart == EE_CHART_BODY || (s32)i == best;

			if (series->total == 0 || (pass == 0) == top)
				continue;

			Color   color = ee_series_color(i, best);
			f32     width = top ? 2.5f : 1.2f;
			bool    have  = false;
			Vector2 last  = { 0, 0 };

			for (u32 k = 0; k <= series->count; k++)
			{
				DashPoint point = k < series->count ? series->points[k] : series->current;

				if (!ee_point_shown(chart, point))
				{
					have = false;
					continue;
				}

				if (!ee_point_in_window(series, k, x_min))
					continue;

				f64     at    = (f64)point.generation < x_min ? x_min : (f64)point.generation;
				f64     value = ee_point_value(chart, point);
				Vector2 now   = { plot.x + (f32)((at - x_min) / x_span) * plot.width, plot.y + plot.height - (f32)((value - y_min) / (y_max - y_min)) * plot.height };

				if (have)
				{
					DrawLineEx(last, (Vector2){ now.x, last.y }, width, color);
					DrawLineEx((Vector2){ now.x, last.y }, now, width, color);
				}

				last = now;
				have = true;
			}

			if (have)
				DrawCircleV(last, top ? 4.0f : 2.5f, color);
		}
	}

	ee_format_generation(label, sizeof(label), x_max);
	ee_text("generation", plot.x + plot.width - ee_text_width("generation", 14), plot.y + plot.height + 24, 14, ee_ink);
}

static void ee_draw_runs(Rectangle area)
{
	Chart chart = ee_dash.chart;
	s32   best  = ee_dash_best();
	f64   lo    = 1e30;
	f64   hi    = -1e30;

	ee_text(chart == EE_CHART_ACCURACY ? "current, per run" : chart == EE_CHART_COST ? "current cost per run" : "current body cost per attempt", area.x, area.y, 18, ee_ink);

	for (u32 i = 0; i < ee_dash.series_count; i++)
	{
		const DashSeries* series = &ee_dash.series[i];

		if (series->total == 0)
			continue;

		f64 value = ee_point_value(chart == EE_CHART_ACCURACY ? EE_CHART_ACCURACY : EE_CHART_COST, series->current);

		lo = value < lo ? value : lo;
		hi = value > hi ? value : hi;
	}

	if (lo > hi)
		return;

	if (chart == EE_CHART_ACCURACY)
	{
		hi = 100.0;
		lo = lo - 2.0;
	}
	else
	{
		lo -= 1.0;
		hi += 1.0;
	}

	u32 columns = ee_dash.series_count > 16 ? 2 : 1;
	u32 per     = (ee_dash.series_count + columns - 1) / columns;
	f32 span    = area.width / columns;
	f32 row     = (area.height - 30) / (f32)(per > 0 ? per : 1);
	f32 size    = row > 18 ? 14.0f : row - 3.0f;
	f32 labels = 0.0f;

	for (u32 i = 0; i < ee_dash.series_count; i++)
	{
		f32 width = ee_text_width(ee_dash.series[i].label, size);

		labels = width > labels ? width : labels;
	}

	f32  track = (span - labels - 16) * (columns > 1 ? 0.3f : 0.45f);
	char text[96];

	for (u32 i = 0; i < ee_dash.series_count; i++)
	{
		const DashSeries* series = &ee_dash.series[i];
		f32               origin = area.x + span * (i / per);
		f32               left   = origin + labels + 16;
		f32               y      = area.y + 30 + row * (i % per) + row / 2;

		ee_text(series->label, origin, y - size / 2, size, ee_ink);

		if (series->total == 0)
		{
			ee_text("waiting", left, y - size / 2, size, ee_muted);
			continue;
		}

		bool  solved = series->current.correct == series->total;
		f64   value  = chart == EE_CHART_ACCURACY ? 100.0 * series->current.correct / series->total : (f64)series->current.cost;
		f32   x      = left + (f32)((value - lo) / (hi - lo)) * track;
		Color color  = chart == EE_CHART_BODY ? ee_groups[series->group % 3] : solved ? ee_good : (s32)i == best ? ee_accent : ee_other;

		DrawLineEx((Vector2){ left, y }, (Vector2){ left + track, y }, 1.0f, ee_faint);
		DrawCircleV((Vector2){ x, y }, row > 14 ? 5.0f : 3.5f, color);

		if (chart == EE_CHART_ACCURACY)
			snprintf(text, sizeof(text), "%5.1f%%  %3u " EE_COST_UNIT "%s", value, series->current.cost, solved && columns == 1 ? "  solved" : "");
		else
			snprintf(text, sizeof(text), "%3u " EE_COST_UNIT "%s", series->current.cost, solved ? "" : "  not solved");

		if (chart != EE_CHART_BODY && series->lineage != i && columns == 1)
		{
			size_t used = strlen(text);

			snprintf(text + used, sizeof(text) - used, "  <- run %u", series->lineage);
		}

		ee_text(text, left + track + 12, y - size / 2, size, ee_ink);
	}
}

static f32 ee_draw_tiles(Rectangle area)
{
	char text[64];
	u32  order[EE_DASH_TILES];
	u32  rank[EE_DASH_TILES];

	u32 columns = 3;
	f32 gap     = 8.0f;
	f32 width   = (area.width - gap * (columns - 1)) / columns;
	f32 height  = 66.0f;
	f32 bottom  = area.y + 28;
	u32 rows    = (u32)((area.height - 28 + gap) / (height + gap));
	u32 shown   = rows * columns < ee_dash.tile_count ? rows * columns : ee_dash.tile_count;

	for (u32 t = 0; t < ee_dash.tile_count; t++)
	{
		const DashTile* tile = &ee_dash.tiles[t];
		u32             j    = t;

		rank[t] = (tile->fresh || tile->optimized || tile->pruned ? 1000000u : 0) + tile->uses;

		while (j > 0 && rank[order[j - 1]] < rank[t])
		{
			order[j] = order[j - 1];
			j--;
		}

		order[j] = t;
	}

	if (shown < ee_dash.tile_count)
		snprintf(text, sizeof(text), "library (%u modules, %u most used shown)", ee_dash.tile_count, shown);
	else
		snprintf(text, sizeof(text), "library (%u modules)", ee_dash.tile_count);

	ee_text(text, area.x, area.y, 18, ee_ink);

	for (u32 t = 0; t < shown; t++)
	{
		const DashTile* tile = &ee_dash.tiles[order[t]];
		Rectangle       box  = { area.x + (t % columns) * (width + gap), area.y + 28 + (t / columns) * (height + gap), width, height };

		bottom = box.y + box.height;

		Color border = tile->pruned ? ee_other : tile->fresh ? ee_accent : tile->optimized ? ee_good : (Color){ 200, 200, 200, 255 };

		DrawRectangleRounded(box, 0.12f, 6, tile->pruned ? ee_dead : ee_tile);
		DrawRectangleRoundedLinesEx(box, 0.12f, 6, tile->fresh || tile->optimized ? 2.5f : 1.0f, border);

		Color ink = tile->pruned ? ee_muted : ee_ink;

		ee_text(tile->name, box.x + 8, box.y + 6, 16, ink);

		if (tile->optimized)
			snprintf(text, sizeof(text), "L%u  %u -> %u " EE_COST_UNIT "  %u>%u", tile->level, tile->old_cost, tile->cost, tile->input_bits, tile->output_bits);
		else
			snprintf(text, sizeof(text), "L%u  %u " EE_COST_UNIT "  %u>%u bit", tile->level, tile->cost, tile->input_bits, tile->output_bits);

		ee_text(text, box.x + 8, box.y + 26, 13, tile->optimized ? ee_good : ee_muted);

		snprintf(text, sizeof(text), "x%u%s", tile->uses, tile->pruned ? "  pruned" : tile->fresh ? "  new" : "");
		ee_text(text, box.x + 8, box.y + 44, 14, tile->fresh ? ee_accent : ink);

		if (tile->pruned)
			DrawLineEx((Vector2){ box.x + 6, box.y + 14 }, (Vector2){ box.x + 8 + ee_text_width(tile->name, 16), box.y + 14 }, 2.0f, ee_muted);
	}

	return bottom;
}

static void ee_draw_families(Rectangle area)
{
	u32  runs[EE_FAMILY_COUNT]   = { 0 };
	u32  blocks[EE_FAMILY_COUNT] = { 0 };
	u32  seen                    = 0;
	u32  all                     = 0;
	char text[96];

	for (u32 r = 0; r < EE_DASH_SERIES; r++)
	{
		if (!ee_dash.family_seen[r])
			continue;

		seen++;

		for (u32 f = 0; f < EE_FAMILY_COUNT; f++)
		{
			runs[f]   += ee_dash.family_blocks[r][f] > 0;
			blocks[f] += ee_dash.family_blocks[r][f];
			all       += ee_dash.family_blocks[r][f];
		}
	}

	snprintf(text, sizeof(text), "templates in module-stage circuits (%u runs)", seen);
	ee_text(text, area.x, area.y, 18, ee_ink);

	if (seen == 0)
	{
		ee_text("no module-stage circuits yet", area.x, area.y + 28, 14, ee_muted);
		return;
	}

	f32 row   = (area.height - 28) / (f32)(EE_FAMILY_COUNT - 1);
	f32 size  = row > 20 ? 14.0f : row - 6.0f;
	f32 name  = ee_text_width("MUXTREE", size) + 24;
	f32 track = area.width * 0.4f;

	for (u32 f = 1; f < EE_FAMILY_COUNT; f++)
	{
		f32 y    = area.y + 28 + row * (f32)(f - 1) + row / 2;
		f32 fill = track * (f32)runs[f] / (f32)seen;

		DrawRectangleRounded((Rectangle){ area.x, y - 6, 12, 12 }, 0.3f, 4, ee_family_fill[f]);
		DrawRectangleRoundedLinesEx((Rectangle){ area.x, y - 6, 12, 12 }, 0.3f, 4, 2.0f, ee_family_line[f]);
		ee_text(ee_family_names[f], area.x + 20, y - size / 2, size, ee_ink);
		DrawRectangleRec((Rectangle){ area.x + name, y - 4, track, 8 }, ee_faint);

		if (fill > 0.0f)
			DrawRectangleRounded((Rectangle){ area.x + name, y - 4, fill, 8 }, 0.5f, 4, ee_family_line[f]);

		snprintf(text, sizeof(text), "%u/%u runs   %u blocks   %.1f%% of blocks", runs[f], seen, blocks[f], all > 0 ? 100.0 * blocks[f] / all : 0.0);
		ee_text(text, area.x + name + track + 12, y - size / 2, size, runs[f] > 0 ? ee_ink : ee_muted);
	}
}

static void ee_draw_events(Rectangle area)
{
	ee_text("events", area.x, area.y, 18, ee_ink);

	for (u32 i = 0; i < ee_dash.event_count; i++)
	{
		f32 y = area.y + 26 + i * 18.0f;

		if (y + 16 > area.y + area.height)
			break;

		ee_text(ee_dash.events[i], area.x, y, 15, i == 0 ? ee_ink : ee_muted);
	}
}

static void ee_draw_header(Rectangle area)
{
	char text[160];
	f64  now = ee_dash_clock();

	snprintf(text, sizeof(text), "%s   round %u/%u", ee_dash.task, ee_dash.round, ee_dash.rounds);
	ee_text(text, area.x, area.y, 26, ee_ink);

	f32 x = area.x + 300;

	for (u32 s = EE_STAGE_MODULE; s <= EE_STAGE_PRUNE; s++)
	{
		Rectangle box     = { x, area.y, 104, 30 };
		bool      current = ee_dash.stage == (Stage)s;
		bool      done    = ee_dash.stage > (Stage)s;

		DrawRectangleRounded(box, 0.25f, 6, current ? ee_accent : done ? ee_faint : ee_paper);
		DrawRectangleRoundedLinesEx(box, 0.25f, 6, 1.0f, current ? ee_accent : ee_other);
		ee_text(ee_stage_names[s], box.x + (box.width - ee_text_width(ee_stage_names[s], 16)) / 2, box.y + 7, 16, current ? WHITE : done ? ee_ink : ee_muted);

		x += 112;
	}

	Rectangle skip     = { x + 16, area.y, 104, 30 };
	bool      hover    = CheckCollisionPointRec(GetMousePosition(), skip);
	bool      skipping = ee_dash_skipping();

	DrawRectangleRounded(skip, 0.25f, 6, skipping || hover ? ee_faint : ee_paper);
	DrawRectangleRoundedLinesEx(skip, 0.25f, 6, 1.0f, ee_other);
	ee_text(skipping ? "skipping" : "skip task", skip.x + (skip.width - ee_text_width(skipping ? "skipping" : "skip task", 16)) / 2, skip.y + 7, 16, skipping ? ee_muted : ee_ink);

	if (!ee_dash.finished && hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
		InterlockedExchange(&ee_dash.skip, 1);

	if (ee_dash.chart != EE_CHART_BODY && ee_dash.series_count > 0)
	{
		u64 generation = 0;

		for (u32 i = 0; i < ee_dash.series_count; i++)
			generation = ee_dash.series[i].current.generation > generation ? ee_dash.series[i].current.generation : generation;

		u32 solved = 0;

		for (u32 i = 0; i < ee_dash.series_count; i++)
			solved += ee_dash.series[i].total > 0 && ee_dash.series[i].current.correct == ee_dash.series[i].total;

		snprintf(text, sizeof(text), "gen %llu/%llu   solved %u/%u   lineages %u/%u   migrations %u", (unsigned long long)generation, (unsigned long long)ee_dash.stage_generations, solved, ee_dash.series_count, ee_dash.lineages, ee_dash.series_count, ee_dash.migration_count);
		ee_text(text, area.x, area.y + 40, 16, ee_muted);
	}

	snprintf(text, sizeof(text), "%s   stage %.0f s   total %.0f s", ee_dash.finished ? "finished" : "running", now - ee_dash.stage_started, now - ee_dash.started);
	ee_text(text, area.x + area.width - ee_text_width(text, 16), area.y + 40, 16, ee_dash.finished ? ee_good : ee_muted);
}

static void ee_final_mark(u32 index)
{
	DashModule* module = &ee_final.modules[index];

	if (module->used)
		return;

	module->used = true;

	for (u32 i = 0; i < module->body.node_count; i++)
		ee_final_mark(module->body.nodes[i].function);
}

static void ee_dash_final(const Library* library, const Netlist* best, const char** input_names, const char** output_names, const char* title)
{
	EnterCriticalSection(&ee_dash.lock);

	memset(&ee_final, 0, sizeof(ee_final));
	ee_dash_copy_modules(ee_final.modules, library);

	ee_final.module_count = library->count;
	ee_final.input_names  = input_names;
	ee_final.output_names = output_names;
	ee_final.best         = *best;

	snprintf(ee_final.title, sizeof(ee_final.title), "%s", title);

	for (u32 i = 0; i < best->node_count; i++)
		ee_final_mark(best->nodes[i].function);

	ee_final.modules[0].used = false;
	ee_final.ready           = true;
	ee_final.show            = true;

	LeaveCriticalSection(&ee_dash.lock);
}

static void ee_port_label(char* out, size_t size, const char* name, u32 width)
{
	if (width > 1)
		snprintf(out, size, "%s[%u:0]", name, width - 1);
	else
		snprintf(out, size, "%s", name);
}

static void ee_draw_net(Rectangle area, const Netlist* net, const DashModule* modules, const char** input_names, const char** output_names, const char* title)
{
	u32  n       = net->input_count;
	u32  column[EE_NET_MAX_INPUTS + EE_NET_CAPACITY];
	u32  row[EE_NET_MAX_INPUTS + EE_NET_CAPACITY];
	u32  per[EE_NET_CAPACITY + 2];
	u32  depth   = 0;
	char text[64];

	ee_text(title, area.x, area.y, 18, ee_ink);

	if (net->node_count > EE_DASH_DRAW_NODES)
	{
		u32 uses[EE_MAX_MODULES] = { 0 };
		f32 y                    = area.y + 34;

		for (u32 i = 0; i < net->node_count; i++)
			uses[net->nodes[i].function]++;

		snprintf(text, sizeof(text), "%u blocks, too many to draw; blocks by module:", net->node_count);
		ee_text(text, area.x, y, 14, ee_muted);

		for (u32 f = 0; f < EE_MAX_MODULES && y + 40 < area.y + area.height; f++)
		{
			if (uses[f] == 0)
				continue;

			y += 20;
			snprintf(text, sizeof(text), "%-12s x%u", modules[f].name, uses[f]);
			ee_text(text, area.x + 16, y, 14, ee_ink);
		}

		return;
	}

	memset(per, 0, sizeof(per));

	for (u32 i = 0; i < n; i++)
	{
		column[i] = 0;
		row[i]    = per[0]++;
	}

	for (u32 i = 0; i < net->node_count; i++)
	{
		const NetNode* node = &net->nodes[i];
		u32            c    = 1;

		for (u32 k = 0; k < node->arity; k++)
			if (ee_net_is_node(net, node->inputs[k]) && column[node->inputs[k].id] + 1 > c)
				c = column[node->inputs[k].id] + 1;

		column[n + i] = c;
		row[n + i]    = per[c]++;
		depth         = c > depth ? c : depth;
	}

	u32 last = depth + 1;

	per[last] = net->output_port_count;

	Rectangle plot    = { area.x, area.y + 30, area.width, area.height - 30 };
	f32       step_x  = plot.width / (f32)(last + 1);
	f32       box_w   = step_x * 0.62f < 150.0f ? step_x * 0.62f : 150.0f;
	f32       box_h   = 30.0f;
	f32       font    = box_w < 70.0f ? 11.0f : 14.0f;

	#define EE_BOX_X(c)    (plot.x + step_x * ((f32)(c) + 0.5f))
	#define EE_BOX_Y(c, r) (plot.y + plot.height * ((f32)(r) + 1.0f) / ((f32)per[c] + 1.0f))

	for (u32 i = 0; i < net->node_count; i++)
	{
		const NetNode*    node   = &net->nodes[i];
		const DashModule* module = &modules[node->function];
		f32               tx     = EE_BOX_X(column[n + i]) - box_w / 2;
		f32               ty     = EE_BOX_Y(column[n + i], row[n + i]);

		for (u32 k = 0; k < node->arity; k++)
		{
			Ref ref = node->inputs[k];

			if (ref.id == EE_REF_ZERO)
				continue;

			u32     c     = column[ref.id];
			f32     ports = ref.id < n ? 1.0f : (f32)modules[net->nodes[ref.id - n].function].output_count;
			Vector2 from  = { EE_BOX_X(c) + box_w / 2, EE_BOX_Y(c, row[ref.id]) + (((f32)ref.port + 0.5f) / ports - 0.5f) * box_h * 0.8f };
			Vector2 to    = { tx, ty + (((f32)k + 0.5f) / (f32)node->arity - 0.5f) * box_h * 0.8f };
			f32     bend  = (to.x - from.x) * 0.5f;

			DrawSplineSegmentBezierCubic(from, (Vector2){ from.x + bend, from.y }, (Vector2){ to.x - bend, to.y }, to, 1.5f, ee_muted);

			if (ref.inverted)
				DrawCircleV((Vector2){ to.x - 4.0f, to.y }, 3.5f, ee_accent);

			u32 width  = module->input_widths[k];
			u32 source = ref.id < n ? net->input_widths[ref.id] : modules[net->nodes[ref.id - n].function].output_widths[ref.port];

			if (width < source)
			{
				if (width == 1)
					snprintf(text, sizeof(text), "[%u]", ref.offset);
				else
					snprintf(text, sizeof(text), "[%u:%u]", ref.offset + width - 1, ref.offset);

				ee_text(text, to.x - ee_text_width(text, 12) - 3, to.y - 13, 12, ee_accent);
			}
		}
	}

	for (u32 j = 0, bit = 0; j < net->output_port_count; j++)
	{
		f32 tx = EE_BOX_X(last) - box_w / 2;
		f32 ty = EE_BOX_Y(last, j);

		for (u32 b = 0; b < net->output_widths[j]; b++, bit++)
		{
			Ref ref = net->outputs[bit];

			if (ref.id == EE_REF_ZERO)
				continue;

			u32     c     = column[ref.id];
			f32     ports = ref.id < n ? 1.0f : (f32)modules[net->nodes[ref.id - n].function].output_count;
			Vector2 from  = { EE_BOX_X(c) + box_w / 2, EE_BOX_Y(c, row[ref.id]) + (((f32)ref.port + 0.5f) / ports - 0.5f) * box_h * 0.8f };
			Vector2 to    = { tx, ty + (((f32)b + 0.5f) / (f32)net->output_widths[j] - 0.5f) * box_h * 0.8f };
			f32     bend  = (to.x - from.x) * 0.5f;

			DrawSplineSegmentBezierCubic(from, (Vector2){ from.x + bend, from.y }, (Vector2){ to.x - bend, to.y }, to, 1.5f, ee_muted);

			if (ref.inverted)
				DrawCircleV((Vector2){ to.x - 4.0f, to.y }, 3.5f, ee_accent);
		}
	}

	for (u32 i = 0; i < n; i++)
	{
		Rectangle box = { EE_BOX_X(0) - box_w / 2, EE_BOX_Y(0, row[i]) - box_h / 2, box_w, box_h };

		ee_port_label(text, sizeof(text), input_names != NULL ? input_names[i] : "in", net->input_widths[i]);
		DrawRectangleRounded(box, 0.3f, 6, (Color){ 216, 240, 216, 255 });
		DrawRectangleRoundedLinesEx(box, 0.3f, 6, 1.5f, (Color){ 46, 125, 50, 255 });
		ee_text(text, box.x + (box.width - ee_text_width(text, font)) / 2, box.y + (box_h - font) / 2, font, ee_ink);
	}

	for (u32 i = 0; i < net->node_count; i++)
	{
		const DashModule* module = &modules[net->nodes[i].function];
		u32               c      = column[n + i];
		Rectangle         box    = { EE_BOX_X(c) - box_w / 2, EE_BOX_Y(c, row[n + i]) - box_h / 2, box_w, box_h };

		DrawRectangleRounded(box, 0.3f, 6, ee_family_fill[module->family]);
		DrawRectangleRoundedLinesEx(box, 0.3f, 6, module->family > 0 ? 2.5f : 1.5f, ee_family_line[module->family]);
		ee_text(module->name,box.x + (box.width - ee_text_width(module->name, font)) / 2, box.y + (box_h - font) / 2, font, ee_ink);
	}

	for (u32 j = 0; j < net->output_port_count; j++)
	{
		Rectangle box = { EE_BOX_X(last) - box_w / 2, EE_BOX_Y(last, j) - box_h / 2, box_w, box_h };

		ee_port_label(text, sizeof(text), output_names != NULL ? output_names[j] : "out", net->output_widths[j]);
		DrawRectangleRounded(box, 0.3f, 6, (Color){ 251, 227, 204, 255 });
		DrawRectangleRoundedLinesEx(box, 0.3f, 6, 1.5f, (Color){ 179, 89, 0, 255 });
		ee_text(text, box.x + (box.width - ee_text_width(text, font)) / 2, box.y + (box_h - font) / 2, font, ee_ink);
	}

	#undef EE_BOX_X
	#undef EE_BOX_Y
}

static void ee_draw_final(f32 w, f32 h, f32 m)
{
	static const char* body_inputs[]  = { "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15" };
	static const char* body_outputs[] = { "y0", "y1", "y2", "y3", "y4", "y5", "y6", "y7" };

	u32  shown[EE_MAX_MODULES];
	u32  count = 0;
	char title[96];

	for (u32 level = 16; level-- > 0;)
		for (u32 i = 1; i < ee_final.module_count; i++)
			if (ee_final.modules[i].used && ee_final.modules[i].level == level)
				shown[count++] = i;

	f32 split = count > 0 ? w * 0.58f : w - m;

	ee_draw_net((Rectangle){ m, 100, split - 2 * m, h - 140 }, &ee_final.best, ee_final.modules, ee_final.input_names, ee_final.output_names, ee_final.title);

	if (count == 0)
		return;

	f32 cell = (h - 140) / (f32)count;

	for (u32 s = 0; s < count; s++)
	{
		const DashModule* module = &ee_final.modules[shown[s]];

		snprintf(title, sizeof(title), "%s   level %u   %u " EE_COST_UNIT, module->name, module->level, module->cost);
		ee_draw_net((Rectangle){ split, 100 + cell * s, w - split - m, cell - 12 }, &module->body, ee_final.modules, body_inputs, body_outputs, title);

		if (s + 1 < count)
			DrawLineEx((Vector2){ split, 100 + cell * (s + 1) - 6 }, (Vector2){ w - m, 100 + cell * (s + 1) - 6 }, 1.0f, ee_faint);
	}

	ee_text("Tab: charts / best model", m, h - 30, 14, ee_muted);
}

#define EE_PICK_FILES       (32)

typedef struct PickFile
{
	char    title[64];
	Library library;
	bool    take[EE_MAX_MODULES];
} PickFile;

typedef struct Picker
{
	u32      file_count;
	PickFile files[EE_PICK_FILES];
	f32      scroll;
} Picker;

static Picker ee_picker;

static void ee_pick_scan(const char* directory)
{
	memset(&ee_picker, 0, sizeof(ee_picker));

	if (!DirectoryExists(directory))
		return;

	FilePathList list = LoadDirectoryFilesEx(directory, ".lib", false);

	for (u32 i = 0; i < list.count && ee_picker.file_count < EE_PICK_FILES; i++)
	{
		PickFile* file = &ee_picker.files[ee_picker.file_count];

		file->library = ee_library_new();

		if (!ee_library_load(&file->library, list.paths[i]) || file->library.count < 2)
		{
			ee_library_free(&file->library);
			continue;
		}

		snprintf(file->title, sizeof(file->title), "%s", GetFileName(list.paths[i]));
		ee_picker.file_count++;
	}

	UnloadDirectoryFiles(list);
}

static bool ee_clicked(Rectangle box)
{
	return IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), box);
}

static bool ee_button(Rectangle box, const char* label, bool primary)
{
	bool hover = CheckCollisionPointRec(GetMousePosition(), box);

	DrawRectangleRounded(box, 0.25f, 6, primary ? (hover ? (Color){ 23, 60, 110, 255 } : ee_accent) : (hover ? ee_faint : ee_paper));
	DrawRectangleRoundedLinesEx(box, 0.25f, 6, 1.0f, primary ? ee_accent : ee_other);
	ee_text(label, box.x + (box.width - ee_text_width(label, 18)) / 2, box.y + (box.height - 18) / 2, 18, primary ? WHITE : ee_ink);

	return ee_clicked(box);
}

static void ee_checkbox(Rectangle box, bool checked, bool locked)
{
	DrawRectangleRounded(box, 0.2f, 4, checked ? (locked ? ee_other : ee_accent) : ee_paper);
	DrawRectangleRoundedLinesEx(box, 0.2f, 4, 1.5f, checked ? (locked ? ee_other : ee_accent) : ee_muted);

	if (checked)
	{
		DrawLineEx((Vector2){ box.x + 4, box.y + box.height * 0.55f }, (Vector2){ box.x + box.width * 0.42f, box.y + box.height - 5 }, 2.5f, WHITE);
		DrawLineEx((Vector2){ box.x + box.width * 0.42f, box.y + box.height - 5 }, (Vector2){ box.x + box.width - 4, box.y + 5 }, 2.5f, WHITE);
	}
}

static u32 ee_pick_selected(void)
{
	Library merged = ee_library_new();

	for (u32 f = 0; f < ee_picker.file_count; f++)
		ee_library_merge(&merged, &ee_picker.files[f].library, ee_picker.files[f].take);

	u32 count = merged.count - 1;

	ee_library_free(&merged);

	return count;
}

static bool ee_pick_frame(void)
{
	static u32 selected = 0;

	f32  w     = (f32)GetScreenWidth();
	f32  h     = (f32)GetScreenHeight();
	f32  m     = 20.0f;
	bool start = false;
	bool dirty = false;
	char text[160];

	ee_picker.scroll += GetMouseWheelMove() * 60.0f;
	ee_picker.scroll  = ee_picker.scroll > 0.0f ? 0.0f : ee_picker.scroll;

	BeginDrawing();
	ClearBackground(ee_paper);

	f32 y = 110 + ee_picker.scroll;

	if (ee_picker.file_count == 0)
		ee_text("no saved libraries in assets/library yet: the run starts with " EE_COST_UNIT " only", m, y, 18, ee_muted);

	for (u32 f = 0; f < ee_picker.file_count; f++)
	{
		PickFile* file = &ee_picker.files[f];
		bool      need[EE_MAX_MODULES];
		bool      all  = true;

		ee_library_requires(&file->library, file->take, need);

		for (u32 i = 1; i < file->library.count; i++)
			all = all && file->take[i];

		Rectangle header = { m, y, 22, 22 };

		ee_checkbox(header, all, false);
		snprintf(text, sizeof(text), "%s   (%u modules)", file->title, file->library.count - 1);
		ee_text(text, m + 34, y + 1, 20, ee_ink);

		if (ee_clicked((Rectangle){ m, y, 34 + ee_text_width(text, 20), 24 }))
		{
			for (u32 i = 1; i < file->library.count; i++)
				file->take[i] = !all;

			dirty = true;
		}

		y += 36;

		u32 columns = (u32)((w - 2 * m) / 300.0f);

		columns = columns < 1 ? 1 : columns;

		f32 tile_w  = (w - 2 * m - 10.0f * (columns - 1)) / columns;
		f32 tile_h  = 70.0f;

		for (u32 i = 1; i < file->library.count; i++)
		{
			const Module* module = &file->library.modules[i];
			u32           slot   = i - 1;
			Rectangle     box    = { m + (slot % columns) * (tile_w + 10), y + (slot / columns) * (tile_h + 10), tile_w, tile_h };
			bool          locked = need[i] && !file->take[i];
			bool          on     = need[i];

			DrawRectangleRounded(box, 0.12f, 6, on ? ee_tile : ee_dead);
			DrawRectangleRoundedLinesEx(box, 0.12f, 6, file->take[i] ? 2.0f : 1.0f, file->take[i] ? ee_accent : (Color){ 200, 200, 200, 255 });
			ee_checkbox((Rectangle){ box.x + 10, box.y + 10, 20, 20 }, on, locked);
			ee_text(module->name, box.x + 40, box.y + 10, 18, on ? ee_ink : ee_muted);

			snprintf(text, sizeof(text), "L%u  %u " EE_COST_UNIT "  %u>%u bit%s", module->level, module->cost, module->input_bits, module->output_bits, locked ? "   needed" : "");
			ee_text(text, box.x + 40, box.y + 38, 14, locked ? ee_accent : ee_muted);

			if (ee_clicked(box))
			{
				file->take[i] = !file->take[i];
				dirty         = true;
			}
		}

		y += ((file->library.count - 2) / columns + 1) * (tile_h + 10) + 24;
	}

	if (dirty || selected == 0)
		selected = ee_pick_selected();

	DrawRectangle(0, 0, (int)w, 96, ee_paper);
	ee_text("library for this run", m, m, 26, ee_ink);
	ee_text("click a module to include it; modules it is built from are added automatically", m, m + 36, 16, ee_muted);

	DrawRectangle(0, (int)(h - 70), (int)w, 70, ee_paper);
	DrawLineEx((Vector2){ 0, h - 70 }, (Vector2){ w, h - 70 }, 1.0f, ee_faint);

	snprintf(text, sizeof(text), EE_COST_UNIT " + %u modules selected", selected);
	ee_text(text, m, h - 46, 18, ee_ink);

	if (ee_button((Rectangle){ w - m - 360, h - 56, 160, 40 }, "clear", false))
	{
		for (u32 f = 0; f < ee_picker.file_count; f++)
			memset(ee_picker.files[f].take, 0, sizeof(ee_picker.files[f].take));

		selected = 0;
	}

	if (ee_button((Rectangle){ w - m - 180, h - 56, 180, 40 }, "start", true) || IsKeyPressed(KEY_ENTER))
		start = true;

	EndDrawing();

	return start;
}

static Library ee_pick_library(void)
{
	Library library = ee_library_new();

	for (u32 f = 0; f < ee_picker.file_count; f++)
	{
		u32 added = ee_library_merge(&library, &ee_picker.files[f].library, ee_picker.files[f].take);

		if (added > 0)
			ee_dash_event("loaded %u modules from %s", added, ee_picker.files[f].title);
	}

	for (u32 f = 0; f < ee_picker.file_count; f++)
		ee_library_free(&ee_picker.files[f].library);

	for (u32 i = 1; i < library.count; i++)
		library.modules[i].pinned = true;

	return library;
}

static void ee_dash_open(void)
{
	SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
	InitWindow(1600, 920, "genetic: evolution dashboard");
	SetTargetFPS(20);

	if (FileExists("C:/Windows/Fonts/consola.ttf"))
	{
		ee_font        = LoadFontEx("C:/Windows/Fonts/consola.ttf", 32, NULL, 0);
		ee_font_loaded = true;

		SetTextureFilter(ee_font.texture, TEXTURE_FILTER_BILINEAR);
	}
	else
		ee_font = GetFontDefault();
}

static void ee_dash_frame(void)
{
	f32 w = (f32)GetScreenWidth();
	f32 h = (f32)GetScreenHeight();
	f32 m = 20.0f;
	f32 split = w * 0.6f;

	BeginDrawing();
	ClearBackground(ee_paper);

	EnterCriticalSection(&ee_dash.lock);

	if (ee_final.ready && IsKeyPressed(KEY_TAB))
		ee_final.show = !ee_final.show;

	ee_draw_header((Rectangle){ m, m, w - 2 * m, 60 });

	if (ee_final.ready && ee_final.show)
	{
		ee_draw_final(w, h, m);
		LeaveCriticalSection(&ee_dash.lock);
		EndDrawing();

		return;
	}

	ee_draw_chart((Rectangle){ m, 100, split - 2 * m, h * 0.52f - 100 });
	ee_draw_families((Rectangle){ m, h * 0.52f + 16, split - 2 * m, 150 });
	ee_draw_events((Rectangle){ m, h * 0.52f + 182, split - 2 * m, h * 0.48f - 198 });
	ee_draw_runs((Rectangle){ split, 100, w - split - m, h * 0.45f - 100 });
	f32 tiles = ee_draw_tiles((Rectangle){ split, h * 0.45f + 10, w - split - m, h * 0.55f - 30 < 28 + 3 * 74 ? h * 0.55f - 30 : 28 + 3 * 74 });

	if (ee_live.valid && h - m - (tiles + 16) > 140)
	{
		char title[128];

		snprintf(title, sizeof(title), "best now: run %u   %.1f%%   %u " EE_COST_UNIT "   %u blocks", ee_live.run, 100.0 * ee_live.correct / ee_live.total, ee_live.cost, ee_live.net.node_count);
		ee_draw_net((Rectangle){ split, tiles + 16, w - split - m, h - m - (tiles + 16) }, &ee_live.net, ee_live.modules, ee_live.input_names, ee_live.output_names, title);
	}

	LeaveCriticalSection(&ee_dash.lock);

	EndDrawing();
}

static void ee_dash_close(void)
{
	if (ee_font_loaded)
		UnloadFont(ee_font);

	CloseWindow();
}

#endif // EE_DASHBOARD_H
