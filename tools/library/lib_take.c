#include "stdio.h"
#include "string.h"
#include "../../include/ee_nodes.h"
#include "../../include/ee_netlist.h"
#include "../../include/ee_library.h"
#include "../../include/ee_store.h"

int main(int argc, char** argv)
{
	if (argc < 4)
	{
		printf("usage: lib_take <source library> <target library> <module name>...\n");
		return 1;
	}

	static Library source;
	static Library target;

	source = ee_library_new();
	target = ee_library_new();

	if (!ee_library_load(&source, argv[1]) || !ee_library_load(&target, argv[2]))
	{
		printf("cannot load %s or %s\n", argv[1], argv[2]);
		return 1;
	}

	for (s32 a = 3; a < argc; a++)
	{
		s32 found = -1;

		for (u32 m = 0; m < source.count; m++)
			if (strcmp(source.modules[m].name, argv[a]) == 0)
				found = (s32)m;

		if (found < 0)
		{
			printf("%s: no module named %s\n", argv[1], argv[a]);
			return 1;
		}

		const Module* module = &source.modules[found];

		for (u32 i = 0; i < module->body.node_count; i++)
		{
			if (module->body.nodes[i].function != 0)
			{
				printf("%s uses other modules in its body, only flat modules are copied\n", argv[a]);
				return 1;
			}
		}

		for (u32 m = 0; m < target.count; m++)
		{
			if (strcmp(target.modules[m].name, argv[a]) == 0)
			{
				printf("%s already has a module named %s\n", argv[2], argv[a]);
				return 1;
			}
		}

		u32 index = ee_library_add(&target, &module->body);

		snprintf(target.modules[index].name, EE_NAME_LENGTH, "%s", module->name);

		target.modules[index].pinned = true;

		printf("copied %s: %u inputs, %u outputs, %u AND\n", module->name, module->input_bits, module->output_bits, module->cost);
	}

	if (!ee_library_save(&target, argv[2]))
	{
		printf("cannot save %s\n", argv[2]);
		return 1;
	}

	printf("saved %s: %u modules\n", argv[2], target.count);

	ee_library_free(&source);
	ee_library_free(&target);

	return 0;
}
