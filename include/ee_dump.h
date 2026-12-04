#ifndef EE_DUMP_H
#define EE_DUMP_H

#include "stdio.h"
#include "ee_nodes.h"
#include "ee_library.h"

#define EE_DUMP_MAGIC       (0x4E474545u)
#define EE_DUMP_VERSION     (5u)

static FILE* ee_file_open(const char* path, const char* mode)
{
	FILE* file = NULL;

	assert(path != NULL);
	assert(mode != NULL);

#ifdef _MSC_VER
	fopen_s(&file, path, mode);
#else
	file = fopen(path, mode);
#endif

	return file;
}

static void ee_write_bytes(FILE* file, const void* data, size_t size)
{
	assert(file != NULL);
	assert(data != NULL);

	size_t written = fwrite(data, 1, size, file);

	assert(written == size);
	(void)written;
}

static void ee_write_u8(FILE* file, u8 value)
{
	ee_write_bytes(file, &value, sizeof(value));
}

static void ee_write_u16(FILE* file, u16 value)
{
	u8 bytes[2];

	bytes[0] = (u8)(value);
	bytes[1] = (u8)(value >> 8);

	ee_write_bytes(file, bytes, sizeof(bytes));
}

static void ee_write_u32(FILE* file, u32 value)
{
	u8 bytes[4];

	bytes[0] = (u8)(value);
	bytes[1] = (u8)(value >> 8);
	bytes[2] = (u8)(value >> 16);
	bytes[3] = (u8)(value >> 24);

	ee_write_bytes(file, bytes, sizeof(bytes));
}

static void ee_write_u64(FILE* file, u64 value)
{
	ee_write_u32(file, (u32)(value));
	ee_write_u32(file, (u32)(value >> 32));
}

static void ee_write_string(FILE* file, const char* string)
{
	size_t length = string != NULL ? strlen(string) : 0;

	assert(length <= UINT8_MAX);

	ee_write_u8(file, (u8)length);

	if (length > 0)
		ee_write_bytes(file, string, length);
}

static void ee_write_names(FILE* file, const char** names, u32 count)
{
	for (u32 i = 0; i < count; i++)
		ee_write_string(file, names != NULL ? names[i] : NULL);
}

static void ee_write_ref(FILE* file, Ref ref)
{
	ee_write_u16(file, ref.id);
	ee_write_u8(file, ref.port);
	ee_write_u8(file, ref.offset);
	ee_write_u8(file, ref.inverted);
}

static void ee_net_dump(const char* path, const Netlist* net, const char** input_names, const char** output_names, const Library* library)
{
	assert(net     != NULL);
	assert(library != NULL);

	FILE* file = ee_file_open(path, "wb");

	assert(file != NULL);

	ee_write_u32(file, EE_DUMP_MAGIC);
	ee_write_u32(file, EE_DUMP_VERSION);
	ee_write_u32(file, net->input_count);
	ee_write_u32(file, net->node_count);
	ee_write_u32(file, net->output_port_count);
	ee_write_u32(file, net->output_count);
	ee_write_u32(file, library->count);

	ee_write_names(file, input_names, net->input_count);

	for (u32 i = 0; i < net->input_count; i++)
		ee_write_u8(file, net->input_widths[i]);

	ee_write_names(file, output_names, net->output_port_count);

	for (u32 p = 0; p < net->output_port_count; p++)
		ee_write_u8(file, net->output_widths[p]);

	for (u32 i = 0; i < library->count; i++)
	{
		const Module* module = &library->modules[i];

		ee_write_string(file, module->name);
		ee_write_u8(file, (u8)module->input_count);

		for (u32 k = 0; k < module->input_count; k++)
			ee_write_u8(file, module->input_widths[k]);

		ee_write_u8(file, (u8)module->output_count);

		for (u32 p = 0; p < module->output_count; p++)
			ee_write_u8(file, module->output_widths[p]);

		ee_write_u8(file, (u8)module->level);
		ee_write_u32(file, module->cost);
		ee_write_u32(file, module->words);

		for (u32 w = 0; w < module->output_bits * module->words; w++)
			ee_write_u64(file, module->truth[w]);
	}

	for (u32 i = 0; i < net->node_count; i++)
	{
		const NetNode* node = &net->nodes[i];

		ee_write_u8(file, node->function);
		ee_write_u8(file, node->arity);

		for (u32 k = 0; k < node->arity; k++)
			ee_write_ref(file, node->inputs[k]);
	}

	for (u32 j = 0; j < net->output_count; j++)
		ee_write_ref(file, net->outputs[j]);

	fclose(file);
}

#endif // EE_DUMP_H
