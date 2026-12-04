#ifndef EE_TRUTHFILE_H
#define EE_TRUTHFILE_H

#define EE_TRUTHFILE_MAX_BITS    (16)
#define EE_TRUTHFILE_MAX_OUTPUTS (32)

typedef struct TruthFile
{
	u32  inputs;
	u32  outputs;
	u32* rows;
	char name[32];
} TruthFile;

static TruthFile ee_truthfile;

static bool ee_truthfile_load(const char* path)
{
	FILE* file = fopen(path, "rb");

	if (file == NULL)
		return false;

	fseek(file, 0, SEEK_END);

	long  size = ftell(file);
	char* text = (char*)malloc((size_t)size + 1);

	assert(text != NULL);

	fseek(file, 0, SEEK_SET);

	size_t got = fread(text, 1, (size_t)size, file);

	fclose(file);
	text[got] = 0;

	u32   outputs = 0;
	u32   length  = 0;
	char* lines[EE_TRUTHFILE_MAX_OUTPUTS];

	for (char* cursor = text; *cursor != 0;)
	{
		while (*cursor == '\r' || *cursor == '\n' || *cursor == ' ')
			cursor++;

		if (*cursor == 0)
			break;

		char* start = cursor;

		while (*cursor == '0' || *cursor == '1')
			cursor++;

		u32 count = (u32)(cursor - start);

		if (count == 0 || outputs == EE_TRUTHFILE_MAX_OUTPUTS || (length != 0 && count != length))
		{
			free(text);
			return false;
		}

		length           = count;
		lines[outputs++] = start;
	}

	u32 inputs = 0;

	while ((1u << inputs) < length)
		inputs++;

	if (outputs == 0 || (1u << inputs) != length || inputs > EE_TRUTHFILE_MAX_BITS)
	{
		free(text);
		return false;
	}

	free(ee_truthfile.rows);

	ee_truthfile.inputs  = inputs;
	ee_truthfile.outputs = outputs;
	ee_truthfile.rows    = (u32*)calloc(length, sizeof(u32));

	assert(ee_truthfile.rows != NULL);

	for (u32 j = 0; j < outputs; j++)
		for (u32 row = 0; row < length; row++)
			ee_truthfile.rows[row] |= (u32)(lines[j][length - 1 - row] - '0') << j;

	const char* base = path;

	for (const char* c = path; *c != 0; c++)
		if (*c == '/' || *c == '\\')
			base = c + 1;

	u32 n = 0;

	for (; base[n] != 0 && base[n] != '.' && n + 1 < sizeof(ee_truthfile.name); n++)
		ee_truthfile.name[n] = base[n];

	ee_truthfile.name[n] = 0;

	free(text);

	return true;
}

static u64 ee_truth_file(u32 row)
{
	return ee_truthfile.rows[row & ((1u << ee_truthfile.inputs) - 1)];
}

static u32 ee_aag_literal(const Netlist* net, const u32* base, Ref ref)
{
	if (ref.id == EE_REF_ZERO)
		return ref.inverted;

	if (ref.id < net->input_count)
		return 2 * (base[ref.id] + ref.offset + 1) + ref.inverted;

	u32 bits = base[net->input_count];

	return 2 * (bits + 1 + (ref.id - net->input_count)) + ref.inverted;
}

static void ee_aig_number(FILE* file, u32 value)
{
	while (value >= 0x80)
	{
		fputc((int)((value & 0x7F) | 0x80), file);
		value >>= 7;
	}

	fputc((int)value, file);
}

static bool ee_net_write_aig(const char* path, const Netlist* net)
{
	u32 base[EE_NET_MAX_INPUTS + 1];
	u32 bits = 0;

	for (u32 i = 0; i < net->input_count; i++)
	{
		base[i]  = bits;
		bits    += net->input_widths[i];
	}

	base[net->input_count] = bits;

	for (u32 i = 0; i < net->node_count; i++)
		if (net->nodes[i].function != EE_GATE || net->nodes[i].arity != 2)
			return false;

	FILE* file = fopen(path, "wb");

	if (file == NULL)
		return false;

	fprintf(file, "aig %u %u 0 %u %u\n", bits + net->node_count, bits, net->output_count, net->node_count);

	for (u32 j = 0; j < net->output_count; j++)
		fprintf(file, "%u\n", ee_aag_literal(net, base, net->outputs[j]));

	for (u32 i = 0; i < net->node_count; i++)
	{
		const NetNode* node = &net->nodes[i];
		u32            lhs  = 2 * (bits + 1 + i);
		u32            a    = ee_aag_literal(net, base, node->inputs[0]);
		u32            b    = ee_aag_literal(net, base, node->inputs[1]);
		u32            high = a > b ? a : b;
		u32            low  = a > b ? b : a;

		assert(lhs > high);

		ee_aig_number(file, lhs - high);
		ee_aig_number(file, high - low);
	}

	fclose(file);

	return true;
}

static bool ee_net_write_aag(const char* path, const Netlist* net)
{
	u32 base[EE_NET_MAX_INPUTS + 1];
	u32 bits = 0;

	for (u32 i = 0; i < net->input_count; i++)
	{
		base[i]  = bits;
		bits    += net->input_widths[i];
	}

	base[net->input_count] = bits;

	for (u32 i = 0; i < net->node_count; i++)
		if (net->nodes[i].function != EE_GATE || net->nodes[i].arity != 2)
			return false;

	FILE* file = fopen(path, "wb");

	if (file == NULL)
		return false;

	fprintf(file, "aag %u %u 0 %u %u\n", bits + net->node_count, bits, net->output_count, net->node_count);

	for (u32 k = 0; k < bits; k++)
		fprintf(file, "%u\n", 2 * (k + 1));

	for (u32 j = 0; j < net->output_count; j++)
		fprintf(file, "%u\n", ee_aag_literal(net, base, net->outputs[j]));

	for (u32 i = 0; i < net->node_count; i++)
	{
		const NetNode* node = &net->nodes[i];

		fprintf(file, "%u %u %u\n", 2 * (bits + 1 + i), ee_aag_literal(net, base, node->inputs[0]), ee_aag_literal(net, base, node->inputs[1]));
	}

	fclose(file);

	return true;
}

#endif // EE_TRUTHFILE_H
