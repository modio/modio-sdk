/*
 *  Copyright (C) 2026 mod.io Pty Ltd. <https://mod.io>
 *
 *  This file is part of the mod.io SDK.
 *
 *  Distributed under the MIT License. (See accompanying file LICENSE or
 *   view online at <https://github.com/modio/modio-sdk/blob/main/LICENSE>)
 *
 */

#pragma once

#include "modio/detail/ModioDefines.h"
#include "modio/core/entities/ModioList.h"
#include "modio/core/entities/ModioGuideInfo.h"
#include "modio/core/entities/ModioPagedResult.h"

namespace Modio
{
	/// @docpublic
	/// @brief Class representing a list of games that may be a page from a larger set of results
	class GuideInfoList : public Modio::PagedResult, public Modio::List<std::vector, Modio::GuideInfo>
	{
	public:
		/// @docpublic
		/// @brief Insert GuideInfoList to the end of this list
		void Append(const Modio::GuideInfoList& Other)
		{
			InternalList.insert(InternalList.end(), std::begin(Other.InternalList), std::end(Other.InternalList));
		}

		/// @docpublic
		/// @brief Insert a GuideInfo to the end of this list
		void Append(const Modio::GuideInfo& GuideInfoData)
		{
			InternalList.push_back(GuideInfoData);
		}
	};

} // namespace Modio
