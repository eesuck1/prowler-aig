import os

root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
s = open(os.path.join(root, 'main.c'), encoding='utf-8').read()


def rep(t, a, b):
    assert t.count(a) == 1, a
    return t.replace(a, b)


t = s
t = rep(t, "#define EE_ROUNDS           (12)", "#define EE_ROUNDS           (4)")
t = rep(t, "static u64 ee_seed(u32 round, u32 run, u64 salt)", """static const char* truthfile_inputs[]  = { "x" };
static const char* truthfile_outputs[] = { "y", "z" };

static Problem ee_truthfile_problem(void)
{
	u8  inputs[1]  = { (u8)ee_truthfile.inputs };
	u8  outputs[2] = { (u8)(ee_truthfile.outputs > 16 ? 16 : ee_truthfile.outputs), (u8)(ee_truthfile.outputs > 16 ? ee_truthfile.outputs - 16 : 0) };
	u32 ports      = ee_truthfile.outputs > 16 ? 2 : 1;

	Problem problem = { ee_truthfile.name, ee_task_new(1, inputs, ports, outputs, ee_truth_file), truthfile_inputs, truthfile_outputs };

	return problem;
}

static u64 ee_seed(u32 round, u32 run, u64 salt)""")
t = rep(t, "Problem* sequence[] = { &mul4 };", """const char* truth_path = getenv("EE_TRUTH");

	if (truth_path == NULL || !ee_truthfile_load(truth_path))
	{
		printf("cannot load truth table from EE_TRUTH\\n");
		return 1;
	}

	Problem  iwls       = ee_truthfile_problem();
	Problem* sequence[] = { &iwls };""")
first_include = t.index('#include "include/')
t = t[:first_include] + t[first_include:]
anchor = t.index("static const char* adder_inputs[]")
t = t[:anchor] + '#include "include/ee_truthfile.h"\n\n' + t[anchor:]
for a in ['"assets/module_%s.bin"', '"assets/%s_round_%u_flat.bin"', '"assets/%s_round_%u_unsolved.bin"', '"assets/%s_round_%u.bin"', '"assets/library/%s.lib"']:
    assert a in t, a
    t = t.replace(a, a.replace('assets/', 'assets/iwls_').replace('assets/iwls_library/', 'assets/library/experiments/iwls_'))
open(os.path.join(root, 'main_iwls.c'), 'w', encoding='utf-8').write('#define EE_DECOMPOSE_B0 (8000000)' + chr(10) + '#define EE_TASK_MAX_BITS (16)' + chr(10) + '#define EE_SAMPLE_FROM_BITS (11)' + chr(10) + '#define EE_SAMPLE_START (256)' + chr(10) + '#define EE_SAMPLE_LIMIT (2048)' + chr(10) + t)
print('ok')
