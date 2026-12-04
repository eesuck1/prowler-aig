#ifndef EE_STORE_H
#define EE_STORE_H

#include "stdio.h"
#include "ee_nodes.h"
#include "ee_netlist.h"
#include "ee_library.h"
#include "ee_dump.h"

#define EE_STORE_MAGIC      (0x424C4545u)
#define EE_STORE_VERSION    (3u)

typedef struct Reader
{
	FILE* file;
	bool  ok;
	u32   version;
} Reader;

static void ee_read_bytes(Reader* reader, void* data, size_t size)
{
	if (!reader->ok)
	{
		memset(data, 0, size);
		return;
	}

	if (fread(data, 1, size, reader->file) != size)
	{
		memset(data, 0, size);
		reader->ok = false;
	}
}

static u8 ee_read_u8(Reader* reader)
{
	u8 value;

	ee_read_bytes(reader, &value, sizeof(value));

	return value;
}

static u16 ee_read_u16(Reader* reader)
{
	u8 bytes[2];

	ee_read_bytes(reader, bytes, sizeof(bytes));

	return (u16)(bytes[0] | (bytes[1] << 8));
}

static u32 ee_read_u32(Reader* reader)
{
	u8 bytes[4];

	ee_read_bytes(reader, bytes, sizeof(bytes));

	return (u32)bytes[0] | ((u32)bytes[1] << 8) | ((u32)bytes[2] << 16) | ((u32)bytes[3] << 24);
}

static void ee_read_string(Reader* reader, char* out, size_t size)
{
	u8   length = ee_read_u8(reader);
	char buffer[256];

	ee_read_bytes(reader, buffer, length);

	buffer[length] = 0;

	snprintf(out, size, "%s", buffer);
}

static Ref ee_read_ref(Reader* reader)
{
	Ref ref;

	ref.id     = ee_read_u16(reader);
	ref.port   = ee_read_u8(reader);
	ref.offset   = ee_read_u8(reader);
	ref.inverted = reader->version >= 2 ? ee_read_u8(reader) : 0;

	return ref;
}

static void ee_store_write_net(FILE* file, const Netlist* net)
{
	ee_write_u32(file, net->input_count);

	for (u32 i = 0; i < net->input_count; i++)
		ee_write_u8(file, net->input_widths[i]);

	ee_write_u32(file, net->output_port_count);

	for (u32 j = 0; j < net->output_port_count; j++)
		ee_write_u8(file, net->output_widths[j]);

	ee_write_u32(file, net->node_count);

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
}

static bool ee_store_read_net(Reader* reader, Netlist* net)
{
	u8 input_widths[EE_NET_MAX_INPUTS];
	u8 output_widths[EE_NET_MAX_OUTPUT_PORTS];

	u32 input_count = ee_read_u32(reader);

	if (input_count > EE_NET_MAX_INPUTS)
		return false;

	for (u32 i = 0; i < input_count; i++)
		input_widths[i] = ee_read_u8(reader);

	u32 output_port_count = ee_read_u32(reader);

	if (output_port_count > EE_NET_MAX_OUTPUT_PORTS)
		return false;

	u32 output_bits = 0;

	for (u32 j = 0; j < output_port_count; j++)
	{
		output_widths[j]  = ee_read_u8(reader);
		output_bits      += output_widths[j];
	}

	if (output_bits > EE_NET_MAX_OUTPUT_BITS)
		return false;

	ee_net_init(net, input_count, input_widths, output_port_count, output_widths);

	u32 node_count = ee_read_u32(reader);

	if (node_count > EE_NET_CAPACITY)
		return false;

	for (u32 i = 0; i < node_count && reader->ok; i++)
	{
		Ref inputs[EE_NODE_ARITY];
		u32 function = ee_read_u8(reader);
		u32 arity    = ee_read_u8(reader);

		if (arity > EE_NODE_ARITY)
			return false;

		for (u32 k = 0; k < arity; k++)
			inputs[k] = ee_read_ref(reader);

		ee_net_add(net, function, arity, inputs);
	}

	for (u32 j = 0; j < net->output_count; j++)
		net->outputs[j] = ee_read_ref(reader);

	return reader->ok;
}

static bool ee_library_save(const Library* library, const char* path)
{
	FILE* file = ee_file_open(path, "wb");

	if (file == NULL)
		return false;

	ee_write_u32(file, EE_STORE_MAGIC);
	ee_write_u32(file, EE_STORE_VERSION);
	ee_write_u32(file, EE_GATE_TRUTH);
	ee_write_u32(file, library->count - 1);

	for (u32 i = 1; i < library->count; i++)
	{
		ee_write_string(file, library->modules[i].name);
		ee_store_write_net(file, &library->modules[i].body);
	}

	fclose(file);

	return true;
}

static bool ee_body_valid(const Library* library, const Netlist* body)
{
	for (u32 i = 0; i < body->node_count; i++)
	{
		const NetNode* node = &body->nodes[i];

		if (node->function >= library->count || node->arity != library->modules[node->function].input_count)
			return false;
	}

	return true;
}

static Ref ee_flip_gate_ref(const Netlist* net, Ref ref)
{
	if (ee_net_is_node(net, ref) && net->nodes[ref.id - net->input_count].function == EE_GATE)
		ref.inverted ^= 1;

	return ref;
}

static void ee_net_flip_gates(Netlist* net)
{
	for (u32 i = 0; i < net->node_count; i++)
		for (u32 k = 0; k < net->nodes[i].arity; k++)
			net->nodes[i].inputs[k] = ee_flip_gate_ref(net, net->nodes[i].inputs[k]);

	for (u32 j = 0; j < net->output_count; j++)
		net->outputs[j] = ee_flip_gate_ref(net, net->outputs[j]);
}

static s32 ee_library_find_name(const Library* library, const char* name)
{
	for (u32 i = 0; i < library->count; i++)
		if (strcmp(library->modules[i].name, name) == 0)
			return (s32)i;

	return -1;
}

static bool ee_net_load_dump(Netlist* net, const char* path, const Library* library)
{
	Reader reader = { ee_file_open(path, "rb"), true, 2 };
	char   name[EE_NAME_LENGTH];
	u8     input_widths[EE_NET_MAX_INPUTS];
	u8     output_widths[EE_NET_MAX_OUTPUT_PORTS];
	s32    remap[EE_MAX_MODULES];

	if (reader.file == NULL)
		return false;

	u32 magic        = ee_read_u32(&reader);
	u32 version      = ee_read_u32(&reader);
	u32 input_count  = ee_read_u32(&reader);
	u32 node_count   = ee_read_u32(&reader);
	u32 port_count   = ee_read_u32(&reader);
	u32 output_count = ee_read_u32(&reader);
	u32 module_count = ee_read_u32(&reader);
	bool ok          = magic == EE_DUMP_MAGIC && version == EE_DUMP_VERSION && input_count <= EE_NET_MAX_INPUTS && port_count <= EE_NET_MAX_OUTPUT_PORTS && node_count <= EE_NET_CAPACITY && module_count <= EE_MAX_MODULES;

	for (u32 i = 0; ok && i < input_count; i++)
		ee_read_string(&reader, name, sizeof(name));

	for (u32 i = 0; ok && i < input_count; i++)
		input_widths[i] = ee_read_u8(&reader);

	for (u32 p = 0; ok && p < port_count; p++)
		ee_read_string(&reader, name, sizeof(name));

	for (u32 p = 0; ok && p < port_count; p++)
		output_widths[p] = ee_read_u8(&reader);

	for (u32 m = 0; ok && m < module_count; m++)
	{
		ee_read_string(&reader, name, sizeof(name));

		remap[m] = ee_library_find_name(library, name);

		u32 inputs = ee_read_u8(&reader);

		for (u32 k = 0; k < inputs; k++)
			ee_read_u8(&reader);

		u32 outputs = ee_read_u8(&reader);
		u32 bits    = 0;

		for (u32 p = 0; p < outputs; p++)
			bits += ee_read_u8(&reader);

		ee_read_u8(&reader);
		ee_read_u32(&reader);

		u32 words = ee_read_u32(&reader);

		for (u32 w = 0; w < bits * words * 2; w++)
			ee_read_u32(&reader);
	}

	if (ok)
		ee_net_init(net, input_count, input_widths, port_count, output_widths);

	ok = ok && net->output_count == output_count;

	for (u32 i = 0; ok && i < node_count; i++)
	{
		Ref inputs[EE_NODE_ARITY];
		u32 function = ee_read_u8(&reader);
		u32 arity    = ee_read_u8(&reader);

		ok = function < module_count && remap[function] >= 0 && arity <= EE_NODE_ARITY && arity == library->modules[remap[function]].input_count;

		for (u32 k = 0; ok && k < arity; k++)
			inputs[k] = ee_read_ref(&reader);

		if (ok)
			ee_net_add(net, (u32)remap[function], arity, inputs);
	}

	for (u32 j = 0; ok && j < output_count; j++)
		net->outputs[j] = ee_read_ref(&reader);

	ok = ok && reader.ok;

	fclose(reader.file);

	return ok;
}

static bool ee_library_load(Library* library, const char* path)
{
	static Netlist body;

	Reader reader = { ee_file_open(path, "rb"), true, 0 };

	if (reader.file == NULL)
		return false;

	u32 magic   = ee_read_u32(&reader);
	u32 version = ee_read_u32(&reader);
	u32 gate    = version >= 3 ? ee_read_u32(&reader) : 0x7;
	u32 count   = ee_read_u32(&reader);

	reader.version = version;
	reader.ok      = reader.ok && magic == EE_STORE_MAGIC && version >= 1 && version <= EE_STORE_VERSION && count < EE_MAX_MODULES;

	for (u32 i = 0; i < count && reader.ok; i++)
	{
		char name[EE_NAME_LENGTH];

		ee_read_string(&reader, name, sizeof(name));

		if (!ee_store_read_net(&reader, &body) || !ee_body_valid(library, &body) || library->count >= EE_MAX_MODULES)
		{
			reader.ok = false;
			break;
		}

		if (gate != EE_GATE_TRUTH)
			ee_net_flip_gates(&body);

		u32 index = ee_library_add(library, &body);

		snprintf(library->modules[index].name, EE_NAME_LENGTH, "%s", name);
	}

	fclose(reader.file);

	return reader.ok;
}

static void ee_library_requires(const Library* library, const bool* take, bool* need)
{
	for (u32 i = 0; i < library->count; i++)
		need[i] = take[i];

	for (u32 i = library->count; i-- > 1;)
	{
		if (!need[i])
			continue;

		for (u32 n = 0; n < library->modules[i].body.node_count; n++)
			need[library->modules[i].body.nodes[n].function] = true;
	}
}

static bool ee_library_has_name(const Library* library, const char* name)
{
	for (u32 i = 0; i < library->count; i++)
		if (strcmp(library->modules[i].name, name) == 0)
			return true;

	return false;
}

static u32 ee_library_merge(Library* dst, const Library* src, const bool* take)
{
	static Netlist body;

	u32  map[EE_MAX_MODULES];
	bool need[EE_MAX_MODULES];
	u32  added = 0;

	ee_library_requires(src, take, need);

	map[EE_GATE] = EE_GATE;

	for (u32 i = 1; i < src->count; i++)
	{
		const Module* module = &src->modules[i];

		map[i] = EE_GATE;

		if (!need[i])
			continue;

		s32 found = ee_library_find_same(dst, module);

		if (found >= 0)
		{
			map[i] = (u32)found;
			continue;
		}

		if (dst->count >= EE_MAX_MODULES)
			break;

		body = module->body;

		for (u32 n = 0; n < body.node_count; n++)
			body.nodes[n].function = (u8)map[body.nodes[n].function];

		u32 index = ee_library_add(dst, &body);

		if (!ee_library_has_name(dst, module->name) || strcmp(dst->modules[index].name, module->name) == 0)
			snprintf(dst->modules[index].name, EE_NAME_LENGTH, "%s", module->name);

		map[i] = index;
		added++;
	}

	return added;
}

#endif // EE_STORE_H
