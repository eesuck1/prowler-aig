#include "stdio.h"
#include "string.h"
#include "../../include/ee_nodes.h"
#include "../../include/ee_netlist.h"
#include "../../include/ee_library.h"
#include "../../include/ee_store.h"

static u32 ee_body_uses(const Netlist* body, u32 function)
{
	u32 uses = 0;

	for (u32 i = 0; i < body->node_count; i++)
		uses += body->nodes[i].function == function;

	return uses;
}

int main(int argc, char** argv)
{
	if (argc < 3)
	{
		printf("usage: lib_remove <library path> <module name> [output path]\n");
		return 1;
	}

	const char* source = argv[1];
	const char* name   = argv[2];
	const char* target = argc > 3 ? argv[3] : argv[1];
	static Library library;

	library = ee_library_new();

	if (!ee_library_load(&library, source))
	{
		printf("cannot load %s\n", source);
		return 1;
	}

	s32 found = -1;

	for (u32 m = 0; m < library.count; m++)
		if (strcmp(library.modules[m].name, name) == 0)
			found = (s32)m;

	if (found < 0)
	{
		printf("%s: no module named %s\n", source, name);
		return 1;
	}

	u32 index = (u32)found;

	for (u32 m = 0; m < library.count; m++)
	{
		if (m != index && ee_body_uses(&library.modules[m].body, index) > 0)
		{
			printf("%s is used in the body of %s, not removed\n", name, library.modules[m].name);
			return 1;
		}
	}

	printf("removing %s: %u inputs, %u outputs, %u AND\n", name, library.modules[index].input_bits, library.modules[index].output_bits, library.modules[index].cost);

	for (u32 m = 0; m < library.count; m++)
	{
		Netlist* body = &library.modules[m].body;

		for (u32 i = 0; i < body->node_count; i++)
			if (body->nodes[i].function > index)
				body->nodes[i].function--;
	}

	free(library.modules[index].truth);

	memmove(&library.modules[index], &library.modules[index + 1], (size_t)(library.count - index - 1) * sizeof(Module));

	library.count--;

	if (!ee_library_save(&library, target))
	{
		printf("cannot save %s\n", target);
		return 1;
	}

	printf("saved %s: %u modules\n", target, library.count);

	ee_library_free(&library);

	return 0;
}
