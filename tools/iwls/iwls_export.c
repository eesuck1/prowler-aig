#define main ee_main_original
#include "../../main_iwls.c"
#undef main

int main(int argc, char** argv)
{
	static Library library;
	static Netlist net;

	if (argc < 4 || !ee_truthfile_load(argv[1]))
		return 1;

	Problem problem = ee_truthfile_problem();

	library = ee_library_new();

	if (!ee_library_load(&library, argv[2]) || !ee_net_load_dump(&net, argv[3], &library))
		return 1;

	bool correct = ee_net_correct(&net, &library, &problem.task);

	printf("%s: correct %d, cost %u, flat %d\n", ee_truthfile.name, correct, ee_net_cost(&net, &library), ee_net_flat(&net));

	if (!correct || argc < 5)
		return correct ? 0 : 1;

	return ee_net_write_aig(argv[4], &net) ? 0 : 1;
}
