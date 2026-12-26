/*
 * nue::d3d on Vulkan: queries and markers. See nue_d3d_vk_list.h.
 *
 * An occlusion query of Vulkan has to begin and end in the same render pass, and only one may run at a time. So the samples are counted in segments, one for each piece
 * of a render pass in which the same set of queries was running, and a query is the sum of its segments.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk_list.h"

#include <algorithm>
#include <thread>

namespace bgfx { namespace nue { namespace d3d
{
	uint32_t newQuery(Recording* _recording, QueryType::Enum _type)
	{
		std::vector<QueryPool>& pools = _recording->queryPools[_type];
		uint32_t index = 0;
		while (index < pools.size() && kQueriesPerPool == pools[index].used) { ++index; }

		if (index == pools.size() )
		{
			VkQueryPoolCreateInfo qpci = { VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, NULL, 0, QueryType::Occlusion == _type ? VK_QUERY_TYPE_OCCLUSION : VK_QUERY_TYPE_TIMESTAMP, kQueriesPerPool, 0 };
			VkQueryPool pool = VK_NULL_HANDLE;
			check(vkCreateQueryPool(s_dev->host.device, &qpci, s_dev->host.allocator, &pool), "vkCreateQueryPool");
			pools.push_back({ pool, 0 });
		}
		if (0 == pools[index].used)
		{
			vkCmdResetQueryPool(_recording->pre, pools[index].pool, 0, kQueriesPerPool);
		}
		return index * kQueriesPerPool + pools[index].used++;
	}

	void openSegment(CommandList* _list)
	{
		Recording* recording = _list->recording.ptr;
		const uint32_t index = newQuery(recording, QueryType::Occlusion);
		vkCmdBeginQuery(_list->cmd(), recording->queryPools[QueryType::Occlusion][index / kQueriesPerPool].pool, index % kQueriesPerPool
			, has(Feature::PreciseOcclusion) ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
		_list->segment = int32_t(index);
		for (const Ref<QueryResult>& result : _list->occlusionResults) { result->segments.push_back(index); }
	}

	void closeSegment(CommandList* _list)
	{
		if (0 <= _list->segment)
		{
			const uint32_t index = uint32_t(_list->segment);
			vkCmdEndQuery(_list->cmd(), _list->recording->queryPools[QueryType::Occlusion][index / kQueriesPerPool].pool, index % kQueriesPerPool);
			_list->segment = -1;
		}
	}

	/// The GPU is done with this recording. Under Device::submitMutex.
	void resolveQueries(Recording* _recording)
	{
		for (const Ref<QueryResult>& result : _recording->results)
		{
			uint64_t sum = 0;
			for (uint32_t index : result->segments)
			{
				uint64_t value = 0;
				vkGetQueryPoolResults(s_dev->host.device, _recording->queryPools[result->type][index / kQueriesPerPool].pool, index % kQueriesPerPool, 1, sizeof(value), &value, sizeof(value), VK_QUERY_RESULT_64_BIT);
				sum += value;
			}
			result->value = QueryType::Timestamp == result->type ? uint64_t(double(sum & s_dev->timestampMask) * s_dev->caps.timestampNs) : sum;
			result->ready = true;
		}
	}

	Query* createQuery(QueryType::Enum _type)
	{
		if (NULL == s_dev || (QueryType::Timestamp == _type && !has(Feature::Timestamps) ) )
		{
			return NULL;
		}
		Query* query = new Query;
		query->type = _type;
		return query;
	}

	void destroy(Query* _query) { if (NULL != _query && NULL != s_dev) { _query->release(); } }

	void beginQuery(CommandList* _list, Query* _query)
	{
		if (!recordingNow(_list) || NULL == _query || QueryType::Occlusion != _query->type
		||  _list->occlusion.end() != std::find(_list->occlusion.begin(), _list->occlusion.end(), _query) )
		{
			return;
		}

		_list->recording->keep(_query);
		closeSegment(_list);
		Ref<QueryResult> result = Ref<QueryResult>::adopt(new QueryResult);
		result->type = QueryType::Occlusion;
		_list->occlusion.push_back(_query);
		_list->occlusionResults.push_back(result);
		if (_list->inPass) { openSegment(_list); }
	}

	void endQuery(CommandList* _list, Query* _query)
	{
		if (!recordingNow(_list) || NULL == _query) { return; }

		Recording* recording = _list->recording.ptr;
		Ref<QueryResult> result;

		if (QueryType::Timestamp == _query->type)
		{
			recording->keep(_query);
			result = Ref<QueryResult>::adopt(new QueryResult);
			result->type = QueryType::Timestamp;
			const uint32_t index = newQuery(recording, QueryType::Timestamp);
			result->segments.push_back(index);
			vkCmdWriteTimestamp(_list->cmd(), VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, recording->queryPools[QueryType::Timestamp][index / kQueriesPerPool].pool, index % kQueriesPerPool);
		}
		else
		{
			const auto it = std::find(_list->occlusion.begin(), _list->occlusion.end(), _query);
			if (it == _list->occlusion.end() ) { return; }
			const auto at = _list->occlusionResults.begin() + (it - _list->occlusion.begin() );
			result = *at;
			closeSegment(_list);
			_list->occlusion.erase(it);
			_list->occlusionResults.erase(at);
			if (_list->inPass && !_list->occlusion.empty() ) { openSegment(_list); }
		}

		recording->results.push_back(result);
		recording->ended.push_back({ _query, result });
	}

	bool getQueryResult(Query* _query, uint64_t* _result, bool _wait)
	{
		if (NULL == s_dev || NULL == _query) { return false; }

		Ref<QueryResult> latest;
		Serial serial;
		{
			std::lock_guard<std::mutex> lock(_query->mutex);
			latest = _query->latest;
			serial = _query->serial;
		}
		if (!latest || (_wait ? !wait(serial) : !isComplete(serial) ) || !latest->ready)
		{
			return false;
		}
		*_result = latest->value;
		return true;
	}

	// ---- Markers

	void beginMarker(CommandList* _list, const char* _name)
	{
		if (recordingNow(_list) && NULL != vkCmdBeginDebugUtilsLabelEXT)
		{
			VkDebugUtilsLabelEXT label = { VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT, NULL, _name, {} };
			vkCmdBeginDebugUtilsLabelEXT(_list->cmd(), &label);
		}
	}

	void endMarker(CommandList* _list)
	{
		if (recordingNow(_list) && NULL != vkCmdEndDebugUtilsLabelEXT) { vkCmdEndDebugUtilsLabelEXT(_list->cmd() ); }
	}

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
