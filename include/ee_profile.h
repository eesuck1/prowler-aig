#pragma once

#include "windows.h"
#include "timeapi.h"
#include "tlhelp32.h"
#include "dbghelp.h"
#include "stdio.h"
#include "stdlib.h"

#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "winmm.lib")

#ifndef EE_PROFILE
#define EE_PROFILE          (0)
#endif

#define EE_PROFILE_SLOTS    (1u << 20)
#define EE_PROFILE_THREADS  (64)

typedef struct ProfileHit
{
	DWORD64 address;
	u64     count;
} ProfileHit;

typedef struct ProfileState
{
	volatile LONG stop;
	HANDLE        thread;
	DWORD         self;
	DWORD         main;
	ProfileHit*   hits;
	u64           samples;
	u64           lost;
} ProfileState;

static ProfileState ee_profile;

static void ee_profile_add(DWORD64 address)
{
	u64 slot = (address * 0x9E3779B97F4A7C15ull) >> 44;

	for (u32 probe = 0; probe < EE_PROFILE_SLOTS; probe++)
	{
		ProfileHit* hit = &ee_profile.hits[(slot + probe) & (EE_PROFILE_SLOTS - 1)];

		if (hit->address == address || hit->address == 0)
		{
			hit->address  = address;
			hit->count   += 1;
			return;
		}
	}

	ee_profile.lost++;
}

static DWORD WINAPI ee_profile_loop(LPVOID parameter)
{
	(void)parameter;

	DWORD  pid = GetCurrentProcessId();
	DWORD  ids[EE_PROFILE_THREADS];
	HANDLE handles[EE_PROFILE_THREADS];
	u32    count = 0;
	u32    tick  = 0;

	timeBeginPeriod(1);

	while (!ee_profile.stop)
	{
		if (tick++ % 500 == 0)
		{
			for (u32 i = 0; i < count; i++)
				CloseHandle(handles[i]);

			count = 0;

			HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
			THREADENTRY32 entry = { sizeof(entry) };

			for (BOOL more = Thread32First(snap, &entry); more && count < EE_PROFILE_THREADS; more = Thread32Next(snap, &entry))
			{
				if (entry.th32OwnerProcessID != pid || entry.th32ThreadID == ee_profile.self || entry.th32ThreadID == ee_profile.main)
					continue;

				HANDLE handle = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, entry.th32ThreadID);

				if (handle == NULL)
					continue;

				ids[count]       = entry.th32ThreadID;
				handles[count++] = handle;
			}

			CloseHandle(snap);
		}

		for (u32 i = 0; i < count; i++)
		{
			if (SuspendThread(handles[i]) == (DWORD)-1)
				continue;

			CONTEXT context;

			context.ContextFlags = CONTEXT_CONTROL;

			if (GetThreadContext(handles[i], &context))
			{
				ee_profile_add(context.Rip);
				ee_profile.samples++;
			}

			ResumeThread(handles[i]);
		}

		Sleep(1);
	}

	for (u32 i = 0; i < count; i++)
		CloseHandle(handles[i]);

	(void)ids;
	timeEndPeriod(1);

	return 0;
}

static void ee_profile_start(void)
{
	if (!EE_PROFILE)
		return;

	ee_profile.hits = (ProfileHit*)calloc(EE_PROFILE_SLOTS, sizeof(ProfileHit));
	ee_profile.main = GetCurrentThreadId();

	ee_profile.thread = CreateThread(NULL, 0, ee_profile_loop, NULL, CREATE_SUSPENDED, &ee_profile.self);

	SetThreadPriority(ee_profile.thread, THREAD_PRIORITY_TIME_CRITICAL);
	ResumeThread(ee_profile.thread);
}

typedef struct ProfileRow
{
	char name[128];
	u64  count;
} ProfileRow;

static u32 ee_profile_merge(ProfileRow* rows, u32 count, u32 limit, const char* name, u64 hits)
{
	for (u32 i = 0; i < count; i++)
		if (strcmp(rows[i].name, name) == 0)
		{
			rows[i].count += hits;
			return count;
		}

	if (count == limit)
		return count;

	strncpy_s(rows[count].name, sizeof(rows[count].name), name, _TRUNCATE);

	rows[count].count = hits;

	return count + 1;
}

static int ee_profile_compare(const void* a, const void* b)
{
	u64 x = ((const ProfileRow*)a)->count;
	u64 y = ((const ProfileRow*)b)->count;

	return x < y ? 1 : x > y ? -1 : 0;
}

static void ee_profile_report(const char* path)
{
	if (!EE_PROFILE)
		return;

	ee_profile.stop = 1;

	WaitForSingleObject(ee_profile.thread, INFINITE);

	HANDLE process = GetCurrentProcess();

	SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
	SymInitialize(process, NULL, TRUE);

	u32         limit = 20000;
	ProfileRow* funcs = (ProfileRow*)calloc(limit, sizeof(ProfileRow));
	ProfileRow* lines = (ProfileRow*)calloc(limit, sizeof(ProfileRow));
	u32         nf    = 0;
	u32         nl    = 0;
	char        buffer[sizeof(SYMBOL_INFO) + 256];

	for (u32 s = 0; s < EE_PROFILE_SLOTS; s++)
	{
		ProfileHit* hit = &ee_profile.hits[s];

		if (hit->address == 0)
			continue;

		SYMBOL_INFO*    symbol = (SYMBOL_INFO*)buffer;
		IMAGEHLP_LINE64 line   = { sizeof(line) };
		DWORD64         offset = 0;
		DWORD           shift  = 0;
		char            label[160];

		memset(buffer, 0, sizeof(buffer));

		symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
		symbol->MaxNameLen   = 255;

		const char* name = SymFromAddr(process, hit->address, &offset, symbol) ? symbol->Name : "?";

		nf = ee_profile_merge(funcs, nf, limit, name, hit->count);

		if (SymGetLineFromAddr64(process, hit->address, &shift, &line))
		{
			const char* file = strrchr(line.FileName, '\\');

			snprintf(label, sizeof(label), "%s:%lu %s", file != NULL ? file + 1 : line.FileName, line.LineNumber, name);
		}
		else
			snprintf(label, sizeof(label), "? %s", name);

		nl = ee_profile_merge(lines, nl, limit, label, hit->count);
	}

	qsort(funcs, nf, sizeof(ProfileRow), ee_profile_compare);
	qsort(lines, nl, sizeof(ProfileRow), ee_profile_compare);

	FILE* out = NULL;

	fopen_s(&out, path, "w");

	if (out != NULL)
	{
		fprintf(out, "samples %llu, lost %llu\n\nfunctions\n", (unsigned long long)ee_profile.samples, (unsigned long long)ee_profile.lost);

		for (u32 i = 0; i < nf && i < 60; i++)
			fprintf(out, "%6.2f%%  %10llu  %s\n", 100.0 * funcs[i].count / ee_profile.samples, (unsigned long long)funcs[i].count, funcs[i].name);

		fprintf(out, "\nlines\n");

		for (u32 i = 0; i < nl && i < 150; i++)
			fprintf(out, "%6.2f%%  %10llu  %s\n", 100.0 * lines[i].count / ee_profile.samples, (unsigned long long)lines[i].count, lines[i].name);

		fclose(out);
	}

	SymCleanup(process);
	free(funcs);
	free(lines);
	free(ee_profile.hits);
}

static LONG WINAPI ee_crash_filter(EXCEPTION_POINTERS* info)
{
	HANDLE process = GetCurrentProcess();
	void*  frames[48];
	USHORT count   = RtlCaptureStackBackTrace(0, 48, frames, NULL);
	char   buffer[sizeof(SYMBOL_INFO) + 256];

	SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
	SymInitialize(process, NULL, TRUE);

	printf("\nCRASH: exception 0x%08lx at %p\n", info->ExceptionRecord->ExceptionCode, info->ExceptionRecord->ExceptionAddress);

	for (USHORT i = 0; i < count; i++)
	{
		SYMBOL_INFO*    symbol = (SYMBOL_INFO*)buffer;
		IMAGEHLP_LINE64 line   = { sizeof(line) };
		DWORD64         offset = 0;
		DWORD           shift  = 0;

		memset(buffer, 0, sizeof(buffer));

		symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
		symbol->MaxNameLen   = 255;

		const char* name = SymFromAddr(process, (DWORD64)frames[i], &offset, symbol) ? symbol->Name : "?";

		if (SymGetLineFromAddr64(process, (DWORD64)frames[i], &shift, &line))
			printf("  %2u %s  %s:%lu\n", i, name, line.FileName, line.LineNumber);
		else
			printf("  %2u %s\n", i, name);
	}

	fflush(stdout);

	return EXCEPTION_EXECUTE_HANDLER;
}

static void ee_crash_install(void)
{
	SetUnhandledExceptionFilter(ee_crash_filter);
}
