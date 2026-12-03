/*
Copyright (c) 2026, NVIDIA CORPORATION. All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the "Software"),
to deal in the Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, sublicense,
and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
DEALINGS IN THE SOFTWARE.
*/

#include "quadtree.h"

#include <chrono>
#include <algorithm>
#include <string.h>

// Compares distance to camera for the nodes.
// We want the closest nodes to render first to maximize Z cull benefits
bool compareQuadNodesForFrontToBackSorting(const QuadNode& a, const QuadNode& b)
{
	return (a.distanceToEyeSquared < b.distanceToEyeSquared);
}


Quadtree::Quadtree()
{
	memset(&m_params, 0, sizeof(m_params));
	memset(&m_stats, 0, sizeof(m_stats));
}

Quadtree::Quadtree(const QuadtreeParams& params)
{
	memset(&m_params, 0, sizeof(m_params));
	memset(&m_stats, 0, sizeof(m_stats));
	reinit(params);
}

void Quadtree::reinit(const QuadtreeParams& params)
{
	bool bNeedToReinitGeometry = false;
	if (params.cellCount != m_params.cellCount || params.generateDiamondPattern != m_params.generateDiamondPattern)
	{
		bNeedToReinitGeometry = true;
	}
	m_params = params;

	// Adjusting cell_count to be the closest multiple of 16 above cell_count 
	// to allow geomorphing to maintain water tightness
	m_params.cellCount = 16 * ((m_params.cellCount + 15) / 16);
	// Clamping to 16..256 range
	if (m_params.cellCount < 16) m_params.cellCount = 16;
	if (m_params.cellCount > 128) m_params.cellCount = 128;

	// Clamping max_edge_length to 2..100 range
	if (m_params.maxEdgeLength < 2.0f) m_params.maxEdgeLength = 2.0f;
	if (m_params.maxEdgeLength > 100.0f) m_params.maxEdgeLength = 100.0f;

	if (bNeedToReinitGeometry)
	{
		// Invalidating the vertex and index data and render list
		m_vertexData.clear();
		m_indexData.clear();
		m_renderList.clear();
		m_maxDepth = 0;

		// Reinit the vertex and index data
		initGeometry();
	}
}

void Quadtree::initGeometry()
{
	// Initializing vertex buffer data
	// It is just the regular grid
	m_vertexData.resize((m_params.cellCount + 1) * (m_params.cellCount + 1));

	for (uint32_t i = 0; i <= m_params.cellCount; i++)
	{
		for (uint32_t j = 0; j <= m_params.cellCount; j++)
		{
			m_vertexData[i * (m_params.cellCount + 1) + j].x = (float)j;
			m_vertexData[i * (m_params.cellCount + 1) + j].y = (float)i;
		}
	}

	// Filling all the possible patch topologies with indices
	for (uint32_t leftSkirt = 0; leftSkirt <= 1; leftSkirt++)
	{
		for (uint32_t rightSkirt = 0; rightSkirt <= 1; rightSkirt++)
		{
			for (uint32_t bottomSkirt = 0; bottomSkirt <= 1; bottomSkirt++)
			{
				for (uint32_t topSkirt = 0; topSkirt <= 1; topSkirt++)
				{
					m_nodeTopologies[leftSkirt][rightSkirt][bottomSkirt][topSkirt].topologyType = leftSkirt + (rightSkirt << 1) + (topSkirt << 2) + (bottomSkirt << 3);
					m_nodeTopologies[leftSkirt][rightSkirt][bottomSkirt][topSkirt].startIndex = (uint32_t)m_indexData.size();

					// Adding inner indices
					uint32_t numInnerIndices = generateInnerIndices(leftSkirt, rightSkirt, bottomSkirt, topSkirt);
					m_nodeTopologies[leftSkirt][rightSkirt][bottomSkirt][topSkirt].numIndices = numInnerIndices;

					// Adding skirt indices
					uint32_t numSkirtIndices = generateSkirtIndices(leftSkirt, rightSkirt, bottomSkirt, topSkirt);
					m_nodeTopologies[leftSkirt][rightSkirt][bottomSkirt][topSkirt].numIndices += numSkirtIndices;
				}
			}
		}
	}
}

// Helper macro to calculate vertex indices for the grids
#define CALC_INDEX(x, y)	(((y) ) * (m_params.cellCount + 1) + (x) )

// Enumerates indices in the inner (regular) portion of the patch, 
// forming grid of triangles with uniform or diamond-looking diagonals.
// Adds indices to m_indexData.
// Returns the number of generated indices.
uint32_t Quadtree::generateInnerIndices(uint32_t leftSkirt, uint32_t rightSkirt, uint32_t bottomSkirt, uint32_t topSkirt)
{
	uint32_t left = leftSkirt;
	uint32_t right = m_params.cellCount - rightSkirt;
	uint32_t bottom = bottomSkirt;
	uint32_t top = m_params.cellCount - topSkirt;
	uint32_t indexCount = 0;

	for (uint32_t i = bottom; i < top; i++)
	{
		for (uint32_t j = left; j < right; j++)
		{
			// Adding indices for 2 triangles, with normal diagonal
			if (((i + j) % 2 == 0) || (!m_params.generateDiamondPattern))
			{
				m_indexData.push_back(CALC_INDEX(j, i));
				m_indexData.push_back(CALC_INDEX(j + 1, i));
				m_indexData.push_back(CALC_INDEX(j + 1, i + 1));
				m_indexData.push_back(CALC_INDEX(j, i));
				m_indexData.push_back(CALC_INDEX(j + 1, i + 1));
				m_indexData.push_back(CALC_INDEX(j, i + 1));
				indexCount += 6;
			}
			// Otherwise adding indices for 2 triangles, with flipped diagonal to form diamond pattern
			else
			{
				m_indexData.push_back(CALC_INDEX(j + 1, i));
				m_indexData.push_back(CALC_INDEX(j + 1, i + 1));
				m_indexData.push_back(CALC_INDEX(j, i + 1));
				m_indexData.push_back(CALC_INDEX(j, i));
				m_indexData.push_back(CALC_INDEX(j + 1, i));
				m_indexData.push_back(CALC_INDEX(j, i + 1));
				indexCount += 6;
			}
		}
	}
	return indexCount;
}

// Enumerates indices in the skirt portion of the patch.
// Adds indices to m_indexData.
// Returns the number of generated indices.
uint32_t Quadtree::generateSkirtIndices(uint32_t leftSkirt, uint32_t rightSkirt, uint32_t bottomSkirt, uint32_t topSkirt)
{
	uint32_t indexCount = 0;

	// Adding indices for bottom skirt triangles if needed
	if (bottomSkirt > 0)
	{
		for (uint32_t i = 0; i < m_params.cellCount; i += 2)
		{
			m_indexData.push_back(CALC_INDEX(i, 0));
			m_indexData.push_back(CALC_INDEX(i + 2, 0));
			m_indexData.push_back(CALC_INDEX(i + 1, 1));
			indexCount += 3;

			if (i != 0 || bottomSkirt != leftSkirt)
			{
				m_indexData.push_back(CALC_INDEX(i, 0));
				m_indexData.push_back(CALC_INDEX(i + 1, 1));
				m_indexData.push_back(CALC_INDEX(i, 1));
				indexCount += 3;
			}

			if (i != m_params.cellCount - 2 || bottomSkirt != rightSkirt)
			{
				m_indexData.push_back(CALC_INDEX(i + 2, 0));
				m_indexData.push_back(CALC_INDEX(i + 2, 1));
				m_indexData.push_back(CALC_INDEX(i + 1, 1));
				indexCount += 3;
			}
		}
	}

	// Adding indices for right skirt triangles if needed
	if (rightSkirt > 0)
	{
		for (uint32_t i = 0; i < m_params.cellCount; i += 2)
		{
			m_indexData.push_back(CALC_INDEX(m_params.cellCount, i));
			m_indexData.push_back(CALC_INDEX(m_params.cellCount, i + 2));
			m_indexData.push_back(CALC_INDEX(m_params.cellCount - 1, i + 1));
			indexCount += 3;

			if (i != 0 || rightSkirt != bottomSkirt)
			{
				m_indexData.push_back(CALC_INDEX(m_params.cellCount, i));
				m_indexData.push_back(CALC_INDEX(m_params.cellCount - 1, i + 1));
				m_indexData.push_back(CALC_INDEX(m_params.cellCount - 1, i));
				indexCount += 3;
			}

			if (i != m_params.cellCount - 2 || rightSkirt != topSkirt)
			{
				m_indexData.push_back(CALC_INDEX(m_params.cellCount, i + 2));
				m_indexData.push_back(CALC_INDEX(m_params.cellCount - 1, i + 2));
				m_indexData.push_back(CALC_INDEX(m_params.cellCount - 1, i + 1));
				indexCount += 3;
			}
		}
	}

	// Adding indices for top skirt triangles if needed
	if (topSkirt > 0)
	{
		for (uint32_t i = 0; i < m_params.cellCount; i += 2)
		{
			m_indexData.push_back(CALC_INDEX(i, m_params.cellCount));
			m_indexData.push_back(CALC_INDEX(i + 1, m_params.cellCount - 1));
			m_indexData.push_back(CALC_INDEX(i + 2, m_params.cellCount));
			indexCount += 3;

			if (i != 0 || topSkirt != leftSkirt)
			{
				m_indexData.push_back(CALC_INDEX(i, m_params.cellCount));
				m_indexData.push_back(CALC_INDEX(i, m_params.cellCount - 1));
				m_indexData.push_back(CALC_INDEX(i + 1, m_params.cellCount - 1));
				indexCount += 3;
			}

			if (i != m_params.cellCount - 2 || topSkirt != rightSkirt)
			{
				m_indexData.push_back(CALC_INDEX(i + 2, m_params.cellCount));
				m_indexData.push_back(CALC_INDEX(i + 1, m_params.cellCount - 1));
				m_indexData.push_back(CALC_INDEX(i + 2, m_params.cellCount - 1));
				indexCount += 3;
			}
		}
	}

	// Adding indices for left skirt triangles if needed
	if (leftSkirt > 0)
	{
		for (uint32_t i = 0; i < m_params.cellCount; i += 2)
		{
			m_indexData.push_back(CALC_INDEX(0, i));
			m_indexData.push_back(CALC_INDEX(1, i + 1));
			m_indexData.push_back(CALC_INDEX(0, i + 2));
			indexCount += 3;

			if (i != 0 || leftSkirt != bottomSkirt)
			{
				m_indexData.push_back(CALC_INDEX(0, i));
				m_indexData.push_back(CALC_INDEX(1, i));
				m_indexData.push_back(CALC_INDEX(1, i + 1));
				indexCount += 3;
			}

			if (i != m_params.cellCount - 2 || leftSkirt != topSkirt)
			{
				m_indexData.push_back(CALC_INDEX(0, i + 2));
				m_indexData.push_back(CALC_INDEX(1, i + 1));
				m_indexData.push_back(CALC_INDEX(1, i + 2));
				indexCount += 3;
			}
		}
	}
	return indexCount;
}

// Calculates squared distance from the node center to camera.
// Called right before adding the node to the list, to avoid recalculating it during quadtree generation.
void Quadtree::calculateDistanceToCameraSquared(QuadNode& quad_node)
{
	WaveWorks::float2 node_center = quad_node.bottomLeft + make_float2(quad_node.worldspaceSize * 0.5f, quad_node.worldspaceSize * 0.5f);
	WaveWorks::float2 eye_vec = node_center - make_float2(m_eyePos.x, m_eyePos.y);
	quad_node.distanceToEyeSquared = eye_vec.x*eye_vec.x + eye_vec.y*eye_vec.y;
}

// Checks the node against view frustum.
// Node is expanded by margin.
bool Quadtree::isNodeVisible(const QuadNode& node)
{
	// Build AABB around node, also expanding it using the margin to account for possible displacements
	WaveWorks::float4 bboxVerts[8];
	bboxVerts[0] = make_float4(node.bottomLeft.x - m_cullMargin, node.bottomLeft.y - m_cullMargin, m_params.meanSeaLevel - m_cullMargin, 1);
	bboxVerts[1] = bboxVerts[0] + make_float4(node.worldspaceSize + 2.0f * m_cullMargin, 0, 0, 0);
	bboxVerts[2] = bboxVerts[0] + make_float4(node.worldspaceSize + 2.0f * m_cullMargin, node.worldspaceSize + 2.0f * m_cullMargin, 0, 0);
	bboxVerts[3] = bboxVerts[0] + make_float4(0, node.worldspaceSize + 2.0f * m_cullMargin, 0, 0);

	bboxVerts[4] = bboxVerts[0] + make_float4(0, 0, m_cullMargin * 2.0f, 0);
	bboxVerts[5] = bboxVerts[1] + make_float4(0, 0, m_cullMargin * 2.0f, 0);
	bboxVerts[6] = bboxVerts[2] + make_float4(0, 0, m_cullMargin * 2.0f, 0);
	bboxVerts[7] = bboxVerts[3] + make_float4(0, 0, m_cullMargin * 2.0f, 0);

	// Transforming AABB to clip space
	WaveWorks::float4 bboxVertsTransformed[8];

	for (uint32_t i = 0; i < 8; i++)
	{
		bboxVertsTransformed[i] = m_matViewProj * bboxVerts[i];
	}

	// Checking all the vertices of AABB against the view frustum in clip space 
	if (bboxVertsTransformed[0].x < -bboxVertsTransformed[0].w && bboxVertsTransformed[1].x < -bboxVertsTransformed[1].w && bboxVertsTransformed[2].x < -bboxVertsTransformed[2].w && bboxVertsTransformed[3].x < -bboxVertsTransformed[3].w &&
		bboxVertsTransformed[4].x < -bboxVertsTransformed[4].w && bboxVertsTransformed[5].x < -bboxVertsTransformed[5].w && bboxVertsTransformed[6].x < -bboxVertsTransformed[6].w && bboxVertsTransformed[7].x < -bboxVertsTransformed[7].w)
		return false;

	if (bboxVertsTransformed[0].x > bboxVertsTransformed[0].w && bboxVertsTransformed[1].x > bboxVertsTransformed[1].w && bboxVertsTransformed[2].x > bboxVertsTransformed[2].w && bboxVertsTransformed[3].x > bboxVertsTransformed[3].w &&
		bboxVertsTransformed[4].x > bboxVertsTransformed[4].w && bboxVertsTransformed[5].x > bboxVertsTransformed[5].w && bboxVertsTransformed[6].x > bboxVertsTransformed[6].w && bboxVertsTransformed[7].x > bboxVertsTransformed[7].w)
		return false;

	if (bboxVertsTransformed[0].y < -bboxVertsTransformed[0].w && bboxVertsTransformed[1].y < -bboxVertsTransformed[1].w && bboxVertsTransformed[2].y < -bboxVertsTransformed[2].w && bboxVertsTransformed[3].y < -bboxVertsTransformed[3].w &&
		bboxVertsTransformed[4].y < -bboxVertsTransformed[4].w && bboxVertsTransformed[5].y < -bboxVertsTransformed[5].w && bboxVertsTransformed[6].y < -bboxVertsTransformed[6].w && bboxVertsTransformed[7].y < -bboxVertsTransformed[7].w)
		return false;

	if (bboxVertsTransformed[0].y > bboxVertsTransformed[0].w && bboxVertsTransformed[1].y > bboxVertsTransformed[1].w && bboxVertsTransformed[2].y > bboxVertsTransformed[2].w && bboxVertsTransformed[3].y > bboxVertsTransformed[3].w &&
		bboxVertsTransformed[4].y > bboxVertsTransformed[4].w && bboxVertsTransformed[5].y > bboxVertsTransformed[5].w && bboxVertsTransformed[6].y > bboxVertsTransformed[6].w && bboxVertsTransformed[7].y > bboxVertsTransformed[7].w)
		return false;

	if (bboxVertsTransformed[0].z < 0.f && bboxVertsTransformed[1].z < 0.f && bboxVertsTransformed[2].z < 0.f && bboxVertsTransformed[3].z < 0.f &&
		bboxVertsTransformed[4].z < 0.f && bboxVertsTransformed[5].z < 0.f && bboxVertsTransformed[6].z < 0.f && bboxVertsTransformed[7].z < 0.f)
		return false;

	if (bboxVertsTransformed[0].z > bboxVertsTransformed[0].w && bboxVertsTransformed[1].z > bboxVertsTransformed[1].w && bboxVertsTransformed[2].z > bboxVertsTransformed[2].w && bboxVertsTransformed[3].z > bboxVertsTransformed[3].w &&
		bboxVertsTransformed[4].z > bboxVertsTransformed[4].w && bboxVertsTransformed[5].z > bboxVertsTransformed[5].w && bboxVertsTransformed[6].z > bboxVertsTransformed[6].w && bboxVertsTransformed[7].z > bboxVertsTransformed[7].w)
		return false;

	return true;
}

// Estimates maximum lenght of single grid cell triangle for the node
// using view dependent parameters 
float Quadtree::estimateGridCellEdgeLength(const QuadNode& quad_node)
{
	float test_edge_size_in_worldspace = quad_node.worldspaceSize / m_params.cellCount;          // Taking the size of the grid cell in worldspace, in meters
	test_edge_size_in_worldspace *= (m_params.geomorphingDegree + 1.0f);                        // Geomorphing allows the vertices to move towards lower LOD vertices, effectively doubling the edge size 
	float one_over_tan_half_FOV_y = m_matProj._22;
	float projection_scaled = one_over_tan_half_FOV_y * m_viewportSize.y * test_edge_size_in_worldspace * 0.5f;

	// Estimate edge length
	// Testing 4x4 points spread uniformly in the node, and picking the largest one,
	// to achieve better behavior in cases with extreme aspect ratios
	float maxEdgeLength = 0;
	float k = 1.0f / 4.0f;
	for (uint32_t i = 0; i < 4; i++)
	{
		for (uint32_t j = 0; j < 4; j++)
		{
			WaveWorks::float2 testPoint = quad_node.bottomLeft +
				make_float2(quad_node.worldspaceSize * k * 0.5f, quad_node.worldspaceSize * k * 0.5f) +
				make_float2(i*quad_node.worldspaceSize * k, j*quad_node.worldspaceSize * k);

			WaveWorks::float3 eye_vec = make_float3(testPoint.x, testPoint.y, m_params.meanSeaLevel) - make_float3(m_eyePos.x, m_eyePos.y, m_eyePos.z);
			float dist = length(eye_vec);
			float projected_edge_size_in_pixels = projection_scaled / dist;
			if (projected_edge_size_in_pixels > maxEdgeLength) maxEdgeLength = projected_edge_size_in_pixels;
		}
	}
	return maxEdgeLength;
}

// A quadtree node is leaf if it doesn't have any sub nodes.
// This function returns false if all the sub node indices for the node are invalid (-1).
bool isLeaf(const QuadNode& node)
{
	return (node.subNodes[0] < 0 && node.subNodes[1] < 0 && node.subNodes[2] < 0 && node.subNodes[3] < 0);
}

// Searches for leaf that includes the point with x, y coordinates
// Returns the leaf index if found, or -1 if not found
int32_t Quadtree::findIndexOfLeafContainingPoint(const WaveWorks::float2& point)
{
	int32_t nodeIndex = -1;
	QuadNode node;

	bool foundRoot = false;

	// Finding the root node that contains this point first
	for (uint32_t i = 0; i< (uint32_t)m_rootNodes.size(); i++)
	{
		if (point.x >= m_rootNodes[i].bottomLeft.x && point.x <= m_rootNodes[i].bottomLeft.x + m_rootNodes[i].worldspaceSize &&
			point.y >= m_rootNodes[i].bottomLeft.y && point.y <= m_rootNodes[i].bottomLeft.y + m_rootNodes[i].worldspaceSize)
		{
			node = m_rootNodes[i];
			foundRoot = true;
			break;
		}
	}

	if (!foundRoot) return -1;

	// Now iteratively finding the leaf that includes this point
	while (!isLeaf(node))
	{
		bool indexFound = false;

		// Looking through sub nodes of current node
		for (uint32_t i = 0; i < 4; i++)
		{
			nodeIndex = node.subNodes[i];

			// Skipping a child node if it does not exist
			if (nodeIndex < 0)	continue;

			QuadNode subNode = m_nodeList[nodeIndex];

			if (point.x >= subNode.bottomLeft.x && point.x <= subNode.bottomLeft.x + subNode.worldspaceSize &&
				point.y >= subNode.bottomLeft.y && point.y <= subNode.bottomLeft.y + subNode.worldspaceSize)
			{
				// If this sub node contains the point, then this node becomes the current node and the search continues deeper, within the sub nodes of this node
				node = subNode;
				indexFound = true;
				break;
			}
		}

		if (!indexFound) return -1;
	}

	return nodeIndex;
}

// Searches for node that includes the point with x, y coordinates, with specified depth in the quadtree structure.
// Returns the node index in m_nodeList if found, or -1 if not found.
int32_t Quadtree::findIndexOfNodeOfThisDepthContainingPoint(const WaveWorks::float2& point, uint32_t depth)
{
	for (uint32_t i = 0; i < (uint32_t)m_searchAccelerator[depth].size(); i++)
	{
		uint32_t index = m_searchAccelerator[depth][i];

		// We need the node to include the point of interest
		if (point.x >= m_nodeList[index].bottomLeft.x && point.x <= m_nodeList[index].bottomLeft.x + m_nodeList[index].worldspaceSize &&
			point.y >= m_nodeList[index].bottomLeft.y && point.y <= m_nodeList[index].bottomLeft.y + m_nodeList[index].worldspaceSize)
		{
			// As soon as we find one node, we can return, as there can be at most one adjacent node with the same depth that includes the point
			// No other nodes including the point and having the same depth exist
			return index;
		}
	}
	return -1;
}

// The following functions find indices of neighbor nodes of the same depth, 
// or return -1 if such nodes do not  exist
int32_t Quadtree::findLeftNeighborWithSameDepth(const QuadNode& node)
{
	WaveWorks::float2 pointLeft = node.bottomLeft + make_float2(-node.worldspaceSize * 0.5f, node.worldspaceSize * 0.5f);
	int32_t index = findIndexOfNodeOfThisDepthContainingPoint(pointLeft, node.depth);
	return index;
}

int32_t Quadtree::findRightNeighborWithSameDepth(const QuadNode& node)
{
	WaveWorks::float2 pointRight = node.bottomLeft + make_float2(node.worldspaceSize * 1.5f, node.worldspaceSize * 0.5f);
	int32_t index = findIndexOfNodeOfThisDepthContainingPoint(pointRight, node.depth);
	return index;
}

int32_t Quadtree::findTopNeighborWithSameDepth(const QuadNode& node)
{
	WaveWorks::float2 pointTop = node.bottomLeft + make_float2(node.worldspaceSize * 0.5f, node.worldspaceSize * 1.5f);
	int32_t index = findIndexOfNodeOfThisDepthContainingPoint(pointTop, node.depth);
	return index;
}

int32_t Quadtree::findBottomNeighborWithSameDepth(const QuadNode& node)
{
	WaveWorks::float2 pointBottom = node.bottomLeft + make_float2(node.worldspaceSize * 0.5f, -node.worldspaceSize * 0.5f);
	int32_t index = findIndexOfNodeOfThisDepthContainingPoint(pointBottom, node.depth);
	return index;
}

// Returns the proper NodeTopology entry (start index and index count)
// for the quad node, according to its skirt configuration, from the lookup array
Quadtree::NodeTopology& Quadtree::selectNodeTopology(const QuadNode& node)
{
	// Finding the indices of the neighbor nodes adjacent to the node 
	// by searching for the indices of nodes that include the points outside the edges of the current node
	WaveWorks::float2 pointLeft = node.bottomLeft + make_float2(-m_params.minPatchLength * 0.5f, node.worldspaceSize * 0.5f);
	WaveWorks::float2 pointRight = node.bottomLeft + make_float2(node.worldspaceSize + m_params.minPatchLength * 0.5f, node.worldspaceSize * 0.5f);
	WaveWorks::float2 pointBottom = node.bottomLeft + make_float2(node.worldspaceSize * 0.5f, -m_params.minPatchLength * 0.5f);
	WaveWorks::float2 pointTop = node.bottomLeft + make_float2(node.worldspaceSize * 0.5f, node.worldspaceSize + m_params.minPatchLength * 0.5f);

	int32_t leftNeighborIndex = findIndexOfLeafContainingPoint(pointLeft);
	int32_t rightNeighborIndex = findIndexOfLeafContainingPoint(pointRight);
	int32_t bottomNeighborIndex = findIndexOfLeafContainingPoint(pointBottom);
	int32_t topNeighborIndex = findIndexOfLeafContainingPoint(pointTop);

	int32_t leftSkirt = 0;
	int32_t rightSkirt = 0;
	int32_t bottomSkirt = 0;
	int32_t topSkirt = 0;

	if (leftNeighborIndex >= 0 && m_nodeList[leftNeighborIndex].worldspaceSize / node.worldspaceSize > 1.99f) leftSkirt = 1;
	if (rightNeighborIndex >= 0 && m_nodeList[rightNeighborIndex].worldspaceSize / node.worldspaceSize > 1.99f) rightSkirt = 1;
	if (bottomNeighborIndex >= 0 && m_nodeList[bottomNeighborIndex].worldspaceSize / node.worldspaceSize > 1.99f) bottomSkirt = 1;
	if (topNeighborIndex >= 0 && m_nodeList[topNeighborIndex].worldspaceSize / node.worldspaceSize > 1.99f) topSkirt = 1;

	return m_nodeTopologies[leftSkirt][rightSkirt][bottomSkirt][topSkirt];
}

// Recursively adds the nodes to quadtree, returns the index of the added node in the list, if node is visible,
// and returns -1 otherwise.
int32_t Quadtree::buildNodeList(QuadNode& node)
{
	// Checking current node against view frustum, and exiting if it is not visible
	if (!isNodeVisible(node)) return -1;

	// Estimate the min grid coverage
	float edgeLength = estimateGridCellEdgeLength(node);

	// Recursively attaching smaller sub-nodes to meet the triangle edge length criteria,
	// if the edges of cells in the current node are too big in screenspace
	bool visible = true;
	if (edgeLength > m_params.maxEdgeLength && node.worldspaceSize > m_params.minPatchLength)
	{
		// Adding subnodes
		QuadNode subNode0 = { node.bottomLeft,                                                                             node.worldspaceSize / 2.0f,{ (int32_t)(-1), (int32_t)(-1), (int32_t)(-1), (int32_t)(-1) }, node.depth + 1, 0 };
		QuadNode subNode1 = { node.bottomLeft + make_float2(node.worldspaceSize / 2.0f, 0),                          node.worldspaceSize / 2.0f,{ (int32_t)(-1), (int32_t)(-1), (int32_t)(-1), (int32_t)(-1) }, node.depth + 1, 0 };
		QuadNode subNode2 = { node.bottomLeft + make_float2(node.worldspaceSize / 2.0f, node.worldspaceSize / 2.0f), node.worldspaceSize / 2.0f,{ (int32_t)(-1), (int32_t)(-1), (int32_t)(-1), (int32_t)(-1) }, node.depth + 1, 0 };
		QuadNode subNode3 = { node.bottomLeft + make_float2(0,                          node.worldspaceSize / 2.0f), node.worldspaceSize / 2.0f,{ (int32_t)(-1), (int32_t)(-1), (int32_t)(-1), (int32_t)(-1) }, node.depth + 1, 0 };

		node.subNodes[0] = buildNodeList(subNode0);
		node.subNodes[1] = buildNodeList(subNode1);
		node.subNodes[2] = buildNodeList(subNode2);
		node.subNodes[3] = buildNodeList(subNode3);

		// If all the calls to build node list for subnodes did not add any subnodes, 
		// then it means the node itseld is not visible
		visible = !isLeaf(node);
	}

	if (!visible)
	{
		return -1;
	}

	// Insert the node to the list
	int32_t index = (int32_t)m_nodeList.size();
	calculateDistanceToCameraSquared(node);
	m_nodeList.push_back(node);

	// Maintaining quadtreee max depth value
	if (node.depth > m_maxDepth) m_maxDepth = node.depth;

	return index;
}

// Rebuilds m_searchAccelerator, vector of vectors, used to accelerate searching for the nodes of the same depth in the quadtree.
void Quadtree::rebuildSearchAccelerator()
{
	m_searchAccelerator.clear();
	for (uint32_t i = 0; i < (uint32_t)m_nodeList.size(); i++)
	{
		// Resizing acceleration structure if needed
		if (m_searchAccelerator.size() < m_nodeList[i].depth + 1)
		{
			m_searchAccelerator.resize(m_nodeList[i].depth + 1);
		}

		// We will only search the nodes, not leaves,
		// because adjacent leaf with the same depth cannot have LOD discontinuity with the node of interest
		if (!isLeaf(m_nodeList[i])) m_searchAccelerator[m_nodeList[i].depth].push_back(i);
	}
}

// Traverses quadtree and finds leaves (nodes without sub-nodes) 
// for which the difference in LOD between itself and left/right/top/bottom adjacent nodes is more than 1.
// Subdivides those leaves to decrease LOD difference and 
// LOD difference > 1 is determined by presence of 2nd generation sub nodes in the adjacent quadrants of the adjacent nodes.
bool Quadtree::refineNodeList()
{
	int32_t index = -1;
	bool refinementHappened = false;

	// Filling up the acceleration structure to search for discontinuities faster
	rebuildSearchAccelerator();

	// Attention, it is ok for the node list to grow while loop runs!
	// The list grows at the end when we find LOD discontinuities and add subnodes for leaves 
	// having LOD discontinuities with neighbors.
	for (uint32_t i = 0; i < m_nodeList.size(); i++)
	{
		bool discontinuityLeft = false;
		bool discontinuityRight = false;
		bool discontinuityTop = false;
		bool discontinuityBottom = false;

		// Refining only the leaf nodes of the original list
		if (!isLeaf(m_nodeList[i])) continue;

		// Minor optimization:
		// The deepest nodes can't be subdivided as there are no nodes subdivided deeper than those in the quadtree.
		// The noodes one depth level above can't be subdivided too, as there are no nodes subdivided more than 1 level deeper than those.
		if (m_nodeList[i].depth >= m_maxDepth - 1) continue;

		// Detecting LOD discontinuities with neighbors
		index = findLeftNeighborWithSameDepth(m_nodeList[i]);
		if (index >= 0)
		{
			QuadNode node = m_nodeList[index];
			if (((node.subNodes[1] >= 0) && !isLeaf(m_nodeList[node.subNodes[1]])) ||
				((node.subNodes[2] >= 0) && !isLeaf(m_nodeList[node.subNodes[2]])))
			{
				discontinuityLeft = true;
			}
		}

		index = findRightNeighborWithSameDepth(m_nodeList[i]);
		if (index >= 0)
		{
			QuadNode node = m_nodeList[index];
			if (((node.subNodes[0] >= 0) && !isLeaf(m_nodeList[node.subNodes[0]])) ||
				((node.subNodes[3] >= 0) && !isLeaf(m_nodeList[node.subNodes[3]])))
			{
				discontinuityRight = true;
			}
		}

		index = findTopNeighborWithSameDepth(m_nodeList[i]);
		if (index >= 0)
		{
			QuadNode node = m_nodeList[index];
			if (((node.subNodes[0] >= 0) && !isLeaf(m_nodeList[node.subNodes[0]])) ||
				((node.subNodes[1] >= 0) && !isLeaf(m_nodeList[node.subNodes[1]])))
			{
				discontinuityTop = true;
			}
		}

		index = findBottomNeighborWithSameDepth(m_nodeList[i]);
		if (index >= 0)
		{
			QuadNode node = m_nodeList[index];

			if (((node.subNodes[2] >= 0) && !isLeaf(m_nodeList[node.subNodes[2]])) ||
				((node.subNodes[3] >= 0) && !isLeaf(m_nodeList[node.subNodes[3]])))
			{
				discontinuityBottom = true;
			}
		}

 		if (discontinuityLeft || discontinuityRight || discontinuityTop || discontinuityBottom)
		{
			QuadNode node = m_nodeList[i];
			QuadNode subNode0 = { node.bottomLeft,                                                                             node.worldspaceSize / 2.0f,{ -1, -1, -1, -1 }, node.depth + 1 };
			QuadNode subNode1 = { node.bottomLeft + make_float2(node.worldspaceSize / 2.0f, 0),                          node.worldspaceSize / 2.0f,{ -1, -1, -1, -1 }, node.depth + 1 };
			QuadNode subNode2 = { node.bottomLeft + make_float2(node.worldspaceSize / 2.0f, node.worldspaceSize / 2.0f), node.worldspaceSize / 2.0f,{ -1, -1, -1, -1 }, node.depth + 1 };
			QuadNode subNode3 = { node.bottomLeft + make_float2(0, node.worldspaceSize / 2.0f),                          node.worldspaceSize / 2.0f,{ -1, -1, -1, -1 }, node.depth + 1 };

			// Initializing distance to camera for the sub nodes 
			calculateDistanceToCameraSquared(subNode0);
			calculateDistanceToCameraSquared(subNode1);
			calculateDistanceToCameraSquared(subNode2);
			calculateDistanceToCameraSquared(subNode3);

			// Resizing the search acceleration vector if needed
			if (m_searchAccelerator.size() < subNode0.depth + 1)
			{
				m_searchAccelerator.resize(subNode0.depth + 1);
			}

			// Setting the proper indexes for the new nodes (all the new nodes will be added at the end of m_nodeList) 
			// and adding the nodes to the list, 
			// also updating search accelerator
			m_nodeList[i].subNodes[0] = (uint32_t)m_nodeList.size();
			m_nodeList.push_back(subNode0);
			m_searchAccelerator[subNode0.depth].push_back(m_nodeList[i].subNodes[0]);

			m_nodeList[i].subNodes[1] = (uint32_t)m_nodeList.size();
			m_nodeList.push_back(subNode1);
			m_searchAccelerator[subNode0.depth].push_back(m_nodeList[i].subNodes[1]);

			m_nodeList[i].subNodes[2] = (uint32_t)m_nodeList.size();
			m_nodeList.push_back(subNode2);
			m_searchAccelerator[subNode0.depth].push_back(m_nodeList[i].subNodes[2]);

			m_nodeList[i].subNodes[3] = (uint32_t)m_nodeList.size();
			m_nodeList.push_back(subNode3);
			m_searchAccelerator[subNode0.depth].push_back(m_nodeList[i].subNodes[3]);

			refinementHappened = true;
		}
	}
	return refinementHappened;
}

// Sorts the nodes.
// We want the closest nodes to render first to maximize Z cull benefits.
void Quadtree::sortNodeListFrontToBack()
{
	m_sortedNodeList = m_nodeList; // copies all the elements from std::vector to std::vector
	std::sort(m_sortedNodeList.begin(), m_sortedNodeList.end(), compareQuadNodesForFrontToBackSorting);
}

bool Quadtree::getNodes(const float4x4& matView, const float4x4& matProj, const WaveWorks::float2& viewportSize, float cullMargin, uint32_t* pNumNodes, QuadtreeNodeRenderingProperties** ppNodes)
{
	// Getting the timestamp before doing the work
	std::chrono::time_point<std::chrono::steady_clock> timePointBefore;
	timePointBefore = std::chrono::steady_clock::now();

	m_viewportSize.x = viewportSize.x;
	m_viewportSize.y = viewportSize.y;

	m_matView = matView;
	m_matProj = matProj;
	m_matViewProj = m_matProj * m_matView;

	// Extracting eye position from the view matrix
	WaveWorks::float3 n1 = make_float3(matView._11, matView._21, matView._31);
	WaveWorks::float3 n2 = make_float3(matView._12, matView._22, matView._32);
	WaveWorks::float3 n3 = make_float3(matView._13, matView._23, matView._33);
	float d1(matView._41);
	float d2(matView._42);
	float d3(matView._43);
	WaveWorks::float3 n2n3 = cross(n2, n3);
	WaveWorks::float3 n3n1 = cross(n3, n1);
	WaveWorks::float3 n1n2 = cross(n1, n2);
	WaveWorks::float3 top = (d1 * n2n3) + (d2 * n3n1) + (d3 * n1n2);
	float denom = dot(n1, n2n3);

	m_eyePos.x = -top.x / denom;
	m_eyePos.y = -top.y / denom;
	m_eyePos.z = -top.z / denom;
	m_eyePos.w = 1.0f;
	m_geomorphCoeff = m_params.geomorphingDegree * 0.5f * m_params.maxEdgeLength / (matProj._22 * m_viewportSize.y);
	m_cullMargin = cullMargin;

	// Preparing to build quadtree
	m_rootNodes.clear();
	m_nodeList.clear();

	// Aligning the origin of the root nodes to the 2x of the size of the grid cells of the root node, to avoid flipping the diamond pattern in root node grids
	float rootPatchLength = m_params.minPatchLength * float(1 << m_params.maxLODNumber);
	float step = (float)rootPatchLength / (float)(m_params.cellCount / 2);
	float originX = step * floorf(m_eyePos.x / step + 0.5f);
	float originY = step * floorf(m_eyePos.y / step + 0.5f);

	// Defining the parameters for root nodes
	// We'll try to populate the node list with 4 root nodes around the origin position
	QuadNode rootNode0 = { make_float2(originX, originY),                                     rootPatchLength,{ (int32_t)(-1), (int32_t)(-1), (int32_t)(-1), (int32_t)(-1) }, 0, 0 };
	QuadNode rootNode1 = { make_float2(originX, originY - rootPatchLength),                   rootPatchLength,{ (int32_t)(-1), (int32_t)(-1), (int32_t)(-1), (int32_t)(-1) }, 0, 0 };
	QuadNode rootNode2 = { make_float2(originX - rootPatchLength, originY),                   rootPatchLength,{ (int32_t)(-1), (int32_t)(-1), (int32_t)(-1), (int32_t)(-1) }, 0, 0 };
	QuadNode rootNode3 = { make_float2(originX - rootPatchLength, originY - rootPatchLength), rootPatchLength,{ (int32_t)(-1), (int32_t)(-1), (int32_t)(-1), (int32_t)(-1) }, 0, 0 };

	calculateDistanceToCameraSquared(rootNode0);
	calculateDistanceToCameraSquared(rootNode1);
	calculateDistanceToCameraSquared(rootNode2);
	calculateDistanceToCameraSquared(rootNode3);

	// Recursively building the quadtree starting with the root nodes.
	// If buildNodeList for a root node returns positive value, it means it was populated which means it was visible, 
	// so we need to add this root node to the list of root nodes.
	// If buildNodeList for a root node returns -1, then it means no nodes in this list would be visible so no need to add the root node.
	if (buildNodeList(rootNode0) >= 0)
	{
		m_rootNodes.push_back(rootNode0);
	}
	if (buildNodeList(rootNode1) >= 0)
	{
		m_rootNodes.push_back(rootNode1);
	}
	if (buildNodeList(rootNode2) >= 0)
	{
		m_rootNodes.push_back(rootNode2);
	}
	if (buildNodeList(rootNode3) >= 0)
	{
		m_rootNodes.push_back(rootNode3);
	}

	// Storing the amount of nodes in the default quadtree we've just generated
	uint32_t defaultAmountOfNodes = (uint32_t)m_nodeList.size();
	uint32_t numRefinementIterations = 0;

	// Iteratively refining (balancing) the quadtree
	while (refineNodeList())
	{
		numRefinementIterations++;
	};

	// Calculating node related stats
	m_stats.numRefinementIterations = numRefinementIterations;

	uint32_t refinedAmountOfNodes = (uint32_t)m_nodeList.size();
	m_stats.numRefinementNodesAdded = refinedAmountOfNodes - defaultAmountOfNodes;
	m_stats.numQuadtreeNodesCreated = refinedAmountOfNodes;

	// Done with quadtree generation, 
	// sorting the resulting list front-to-back.
	// The validity of subnode indices in the nodes will be broken after sorting the list.
	sortNodeListFrontToBack();

	// Clearing the vector of QuadtreeNodeRenderingProperties structures
	m_renderList.clear();

	// Now filling the vector
	for (uint32_t i = 0; i < (uint32_t)m_sortedNodeList.size(); i++)
	{
		QuadNode& node = m_sortedNodeList[i];

		// We only render the leafs, iow nodes without the subnodes
		if (!isLeaf(node)) continue;

		// Checking adjacent patches and selecting mesh pattern
		// This method works with unsorted list so the subnode indices are not broken.
		NodeTopology& topology = selectNodeTopology(node);

		QuadtreeNodeRenderingProperties renderProperties;

		// Filling the structure
		float morphSign = 1.0f;
		if (m_params.generateDiamondPattern) morphSign = (node.depth % 2 == 0) ? 1.0f : -1.0f;
		float morphDistanceConstant = m_geomorphCoeff * float(m_params.cellCount) / node.worldspaceSize;

		renderProperties.startIndex = topology.startIndex;
		renderProperties.numIndices = topology.numIndices;
		renderProperties.patchType = topology.topologyType;
		renderProperties.patchWorldspaceOrigin = node.bottomLeft;
		renderProperties.patchWorldspaceScale = node.worldspaceSize / float(m_params.cellCount);
		renderProperties.geomorphingDistanceConstant = morphDistanceConstant;
		renderProperties.geomorphingSign = morphSign;
		
		// Now adding the structure to the vector
		m_renderList.push_back(renderProperties);
	}

	m_stats.numQuadtreeNodesForRendering = (uint32_t)m_renderList.size();

	// Getting the timestamp after the work and calculating time
	std::chrono::time_point<std::chrono::steady_clock> timePointAfter;
	timePointAfter = std::chrono::steady_clock::now();
	if (std::chrono::steady_clock::is_steady)
	{
		std::chrono::nanoseconds nanoSeconds = timePointAfter - timePointBefore;
		m_stats.quadtreeCPUUpdateTime = std::max(0.0f, nanoSeconds.count() / 1000000.0f);
	}

	// Initializing pointers
	if (m_renderList.size() == 0)
	{
		// Nothing to render!
		*pNumNodes = 0;
		*ppNodes = nullptr;
		return false;
	}
	else
	{
		*pNumNodes = (uint32_t)m_renderList.size();
		*ppNodes = m_renderList.data();
		return true;
	}
}

void Quadtree::getStats(QuadtreeStats& stats) const
{
	stats = m_stats;
}

bool Quadtree::getGeometryData(uint32_t* pNumVertices, WaveWorks::float2** ppVertexPositions, uint32_t* pNumIndices, uint32_t** ppIndices)
{
	if ((m_vertexData.size() == 0) || (m_indexData.size() == 0))
	{
		*pNumVertices = 0;
		*pNumIndices = 0;
		*ppVertexPositions = nullptr;
		*ppIndices = nullptr;
		return false;
	}
	else
	{
		*pNumVertices = (uint32_t)m_vertexData.size();
		*ppVertexPositions = m_vertexData.data();
		*pNumIndices = (uint32_t)m_indexData.size();
		*ppIndices = m_indexData.data();
		return true;
	}
}

