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

#pragma once

#include "vector_math.h"

#include <vector>

struct QuadtreeParams
{
	// The number of cells in the geometry patches along X and Y axes. 
	// The amount of generated vertices for patches representing the quadtree nodes is (cell_count + 1)*(cell_count + 1).
	// Adjusted to the closest multiple of 16 from above internally in the range of 16..128 so geomorphing can generate watertight geometry.
	uint32_t cellCount;

	// The size of the smallest geometry patch representing quadtree node in world space, in meters (i.e. the size of a finest LOD patch)
	float minPatchLength;

	// The LOD of the root node patches used to build quadtree. This determines the furthest
	// coverage of the water surface from the eye point as min_patch_length*(2^max_LOD_number) in meters
	uint32_t maxLODNumber;

	// The upper limit of the length in pixels that an edge of triangle of the generated geometry can cover in screen space. 
	// Quadtree generator will try to generate geometry that respects this parameter. 
	// Clamped to 2..100 range internally.
	float maxEdgeLength;

	// The mean ocean level in meters, it is used internally for culling the quadtree nodes against view frustum.
	float meanSeaLevel;

	// The flag that defines whether cell diagonals should be uniform or alternating (forming diamond pattern)
	bool generateDiamondPattern;

	// The degree of geomorphing to use, in the range [0,1]
	float geomorphingDegree;
};

struct QuadtreeStats
{
	// The total amount of quadtree nodes created internally during visibility and LOD based quadtree subdivision.
	uint32_t numQuadtreeNodesCreated;

	// The total amount of quadtree nodes to be rendered.
	uint32_t numQuadtreeNodesForRendering;

	// The total number of nodes added by subdividing existing nodes during quadtree refinement (balancing) to avoid LOD discontinuities between adjacent quadtree nodes.
	// If this value is not zero, then some of the quadtree nodes are excessively subdivided, 
	// and quadtree parameters should be adjusted to use quadtree structure more efficiently.
	uint32_t numRefinementNodesAdded;

	// The total number of quadtree refinement iterations that quadtree generator had to run 
	// to rebuild quadtree to avoid LOD discontinuities between adjacent quadtree nodes.
	// If this value is not zero, then the quadtree parameters should be adjusted to use quadtree structure more efficiently.
	uint32_t numRefinementIterations;

	// CPU time spent on quadtree generation in update, measured in milliseconds (1e-3 sec)
	float quadtreeCPUUpdateTime;
};

struct QuadtreeNodeRenderingProperties
{
	uint32_t startIndex;                        // Argument to draw call
	uint32_t numIndices;                        // Argument to draw call
	uint32_t patchType;                         // Can be used to sort patch topologies by type and draw multiple patches with same topology in a single draw call using instancing
	WaveWorks::float2 patchWorldspaceOrigin;    // This and the following parameters can be used either in constant buffer or in instance buffer to move, scale and geomorph patch representing quadtree node
	float patchWorldspaceScale;
	float geomorphingDistanceConstant;
	float geomorphingSign;
};

// Utility structs
struct QuadNode
{
	WaveWorks::float2 bottomLeft;
	float worldspaceSize;
	int32_t subNodes[4];
	uint32_t depth;
	float distanceToEyeSquared;
};

struct Rect
{
	int32_t left;
	int32_t top;
	int32_t right;
	int32_t bottom;
};

class Quadtree
{
public:
	Quadtree();
	Quadtree(const QuadtreeParams& param);

	void reinit(const QuadtreeParams& param);
	bool getNodes(const float4x4& matView, const float4x4& matProj, const WaveWorks::float2& viewportSize, float cullMargin, uint32_t* pNumNodes, QuadtreeNodeRenderingProperties** ppNodes);
	bool getGeometryData(uint32_t* pNumVertices, WaveWorks::float2** ppVertexPositions, uint32_t* pNumIndices, uint32_t** ppIndices);
	void getStats(QuadtreeStats& stats) const;

private:
	QuadtreeParams m_params;

	// View-dependent parameters
	WaveWorks::float4 m_eyePos;
	float4x4 m_matView;
	float4x4 m_matProj;
	float4x4 m_matViewProj;
	WaveWorks::float2 m_viewportSize;
	float m_geomorphCoeff;
	float m_cullMargin;

	// We generate watertight geometry patches that include various combinations 
	// of internal grid and skirts, so different nodes use different topologies for geometry.
	// The amount of possible topologies is limited, 
	// all the topologies are described by array of the following structures
	struct NodeTopology
	{
		uint32_t startIndex;                   // Start index in the m_indexData array
		uint32_t numIndices;                   // Number of indices needed to render the node
		uint32_t topologyType;                 // A number that describes topology type and allows sorting by topology type during rendering on application side
		                                       // to use instancing and decrease amount of API calls
	};

	// Topology lookup array, filled at init time.
	NodeTopology m_nodeTopologies[2][2][2][2];
	
	// Picks a proper mesh topology for the node according to the adjacent nodes.
	NodeTopology& selectNodeTopology(const QuadNode& node);

	// Vertex data for quadtree node patches. All ther patches have same amount of vertices, 
	// but indexed differently, which gives different topologies.
	std::vector<WaveWorks::float2> m_vertexData;
	
	// Index data combining indices for for all the topologies 
	// representing quadtree node patches. 
	std::vector<uint32_t> m_indexData;

	// Node lists
	std::vector<QuadNode> m_rootNodes;			    // We start recursive creation with trying to create 4 root nodes which are the largest nodes in the worldspace. These are 4 very first entries in m_nodeList
	std::vector<QuadNode> m_nodeList;			    // List of nodes built and maintained in the quadtree.
	std::vector<QuadNode> m_sortedNodeList;			// List of nodes sorted front to back

	std::vector< std::vector<uint32_t> > m_searchAccelerator; // Node indices from m_nodeList rearranged for fast search: 1st vector holds indices of all the nodes with depth = 0, 
															  // 2nd vector holds indices of all the nodes with depth = 1, etc. 
	
	std::vector<QuadtreeNodeRenderingProperties> m_renderList;	// The list of node QuadtreeNodeRenderingProperties built internally and exposed to the application 

	uint32_t m_maxDepth;                            // The depth of the deepest quadtree node

	// Stats
	QuadtreeStats m_stats;

	// Private utility functions
	void initGeometry();
	uint32_t generateInnerIndices(uint32_t leftSkirt, uint32_t rightSkirt, uint32_t bottomSkirt, uint32_t topSkirt);
	uint32_t generateSkirtIndices(uint32_t leftSkirt, uint32_t rightSkirt, uint32_t bottomSkirt, uint32_t topSkirt);

	void sortNodeListFrontToBack();

	int32_t buildNodeList(QuadNode& quad_node);
	void rebuildSearchAccelerator();
	bool refineNodeList(); 

	float estimateGridCellEdgeLength(const QuadNode& node);
	int32_t findIndexOfLeafContainingPoint(const WaveWorks::float2& point);
	int32_t findIndexOfNodeOfThisDepthContainingPoint(const WaveWorks::float2& point, uint32_t depth);

	int32_t findLeftNeighborWithSameDepth(const QuadNode& node);
	int32_t findRightNeighborWithSameDepth(const QuadNode& node);
	int32_t findTopNeighborWithSameDepth(const QuadNode& node);
	int32_t findBottomNeighborWithSameDepth(const QuadNode& node);

	void calculateDistanceToCameraSquared(QuadNode& node);
	bool isNodeVisible(const QuadNode& node);
};

