#ifndef EE_NETLIST_H
#define EE_NETLIST_H

#include "ee_nodes.h"

#define EE_GATE             (0)
#define EE_COST_AIG         (1)
#define EE_NET_CAPACITY         (1024)
#define EE_NET_MAX_INPUTS       (EE_NODE_ARITY)
#define EE_NET_MAX_OUTPUT_PORTS (16)
#define EE_NET_MAX_OUTPUT_BITS  (32)

typedef struct NetNode
{
	u8  function;
	u8  arity;
	Ref inputs[EE_NODE_ARITY];
} NetNode;

typedef struct Netlist
{
	u32     input_count;
	u8      input_widths[EE_NET_MAX_INPUTS];
	u32     output_port_count;
	u8      output_widths[EE_NET_MAX_OUTPUT_PORTS];
	u32     output_count;
	Ref     outputs[EE_NET_MAX_OUTPUT_BITS];
	u32     node_count;
	NetNode nodes[EE_NET_CAPACITY];
} Netlist;

static void ee_net_init(Netlist* net, u32 input_count, const u8* input_widths, u32 output_port_count, const u8* output_widths)
{
	assert(net != NULL);
	assert(input_count       <= EE_NET_MAX_INPUTS);
	assert(output_port_count <= EE_NET_MAX_OUTPUT_PORTS);

	net->input_count       = input_count;
	net->output_port_count = output_port_count;
	net->output_count      = 0;
	net->node_count        = 0;

	for (u32 i = 0; i < input_count; i++)
		net->input_widths[i] = input_widths[i];

	for (u32 j = 0; j < output_port_count; j++)
	{
		net->output_widths[j]  = output_widths[j];
		net->output_count     += output_widths[j];
	}

	assert(net->output_count <= EE_NET_MAX_OUTPUT_BITS);
}

static u32 ee_net_add(Netlist* net, u32 function, u32 arity, const Ref* inputs)
{
	assert(net->node_count < EE_NET_CAPACITY);
	assert(arity <= EE_NODE_ARITY);

	NetNode* node = &net->nodes[net->node_count];

	memset(node, 0, sizeof(NetNode));

	node->function = (u8)function;
	node->arity    = (u8)arity;

	for (u32 k = 0; k < arity; k++)
		node->inputs[k] = inputs[k];

	return net->input_count + net->node_count++;
}

static bool ee_net_is_node(const Netlist* net, Ref ref)
{
	return ref.id != EE_REF_ZERO && ref.id >= net->input_count;
}

static Ref ee_net_remap(const Netlist* net, Ref ref, const u32* position)
{
	if (!ee_net_is_node(net, ref))
		return ref;

	ref.id = (u16)(net->input_count + position[ref.id - net->input_count]);

	return ref;
}

static bool ee_net_sort(Netlist* net)
{
	NetNode sorted[EE_NET_CAPACITY];

	u32 count = net->node_count;
	u32 order[EE_NET_CAPACITY];
	u32 position[EE_NET_CAPACITY];
	u8  pending[EE_NET_CAPACITY];
	u32 done = 0;

	for (u32 i = 0; i < count; i++)
	{
		pending[i]  = 1;
		position[i] = UINT32_MAX;
	}

	while (done < count)
	{
		bool progress = false;

		for (u32 i = 0; i < count; i++)
		{
			if (!pending[i])
				continue;

			bool ready = true;

			for (u32 k = 0; k < net->nodes[i].arity; k++)
			{
				Ref ref = net->nodes[i].inputs[k];

				if (ee_net_is_node(net, ref) && position[ref.id - net->input_count] == UINT32_MAX)
					ready = false;
			}

			if (!ready)
				continue;

			pending[i]   = 0;
			position[i]  = done;
			order[done]  = i;
			done        += 1;
			progress     = true;
		}

		if (!progress)
			return false;
	}

	for (u32 j = 0; j < count; j++)
	{
		sorted[j] = net->nodes[order[j]];

		for (u32 k = 0; k < sorted[j].arity; k++)
			sorted[j].inputs[k] = ee_net_remap(net, sorted[j].inputs[k], position);
	}

	for (u32 j = 0; j < net->output_count; j++)
		net->outputs[j] = ee_net_remap(net, net->outputs[j], position);

	memcpy(net->nodes, sorted, count * sizeof(NetNode));

	return true;
}

static Ref ee_net_alias(const Netlist* net, const u8* folded, const Ref* alias, Ref ref)
{
	if (!ee_net_is_node(net, ref) || !folded[ref.id - net->input_count])
		return ref;

	return ee_ref_flip(alias[ref.id - net->input_count], ref.inverted);
}

static void ee_net_fold(Netlist* net)
{
	u8  folded[EE_NET_CAPACITY] = { 0 };
	Ref alias[EE_NET_CAPACITY];

	for (u32 i = 0; i < net->node_count; i++)
	{
		NetNode* node = &net->nodes[i];

		for (u32 k = 0; k < node->arity; k++)
			node->inputs[k] = ee_net_alias(net, folded, alias, node->inputs[k]);

		if (node->function != EE_GATE || node->arity != 2 || !ee_ref_same(node->inputs[0], node->inputs[1]))
			continue;

		folded[i] = 1;
		alias[i]  = node->inputs[0].inverted == node->inputs[1].inverted ? node->inputs[0] : ee_ref(EE_REF_ZERO, 0, 0);
	}

	for (u32 j = 0; j < net->output_count; j++)
		net->outputs[j] = ee_net_alias(net, folded, alias, net->outputs[j]);
}

static void ee_net_compact(Netlist* net)
{
	u32 count = net->node_count;
	u8  used[EE_NET_CAPACITY] = { 0 };
	u32 remap[EE_NET_CAPACITY];

	if (EE_COST_AIG)
		ee_net_fold(net);

	for (u32 j = 0; j < net->output_count; j++)
		if (ee_net_is_node(net, net->outputs[j]))
			used[net->outputs[j].id - net->input_count] = 1;

	for (u32 i = count; i-- > 0;)
	{
		if (!used[i])
			continue;

		for (u32 k = 0; k < net->nodes[i].arity; k++)
		{
			Ref ref = net->nodes[i].inputs[k];

			if (!ee_net_is_node(net, ref))
				continue;

			assert(ref.id < net->input_count + i);

			used[ref.id - net->input_count] = 1;
		}
	}

	u32 kept = 0;

	for (u32 i = 0; i < count; i++)
	{
		if (!used[i])
			continue;

		NetNode node = net->nodes[i];

		for (u32 k = 0; k < node.arity; k++)
			node.inputs[k] = ee_net_remap(net, node.inputs[k], remap);

		remap[i]          = kept;
		net->nodes[kept]  = node;
		kept             += 1;
	}

	for (u32 j = 0; j < net->output_count; j++)
		net->outputs[j] = ee_net_remap(net, net->outputs[j], remap);

	net->node_count = kept;
}

static u32 ee_net_count_function(const Netlist* net, u32 function)
{
	u32 count = 0;

	for (u32 i = 0; i < net->node_count; i++)
		if (net->nodes[i].function == function)
			count++;

	return count;
}

static u32 ee_net_input_bits(const Netlist* net)
{
	u32 bits = 0;

	for (u32 i = 0; i < net->input_count; i++)
		bits += net->input_widths[i];

	return bits;
}

#endif // EE_NETLIST_H
