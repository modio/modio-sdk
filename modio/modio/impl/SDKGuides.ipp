/*
 *  Copyright (C) 2026 mod.io Pty Ltd. <https://mod.io>
 *
 *  This file is part of the mod.io SDK.
 *
 *  Distributed under the MIT License. (See accompanying file LICENSE or
 *   view online at <https://github.com/modio/modio-sdk/blob/main/LICENSE>)
 *
 */

#include "modio/detail/ops/guide/ListAllGuidesOp.h"
#include "modio/impl/SDKPreconditionChecks.h"

namespace Modio
{
	MODIOSDK_API void ListAllGuidesAsync(
		Modio::FilterParams Filter,
		std::function<void(Modio::ErrorCode, Modio::Optional<Modio::GuideInfoList>)> Callback)
	{
		Modio::Detail::SDKSessionData::EnqueueTask(
			[Filter = std::move(Filter), Callback = std::move(Callback)]() mutable {
				if (Modio::Detail::RequireSDKIsInitialized(Callback) && 
					Modio::Detail::RequireNotRateLimited(Callback))
				{
					Modio::Detail::ListAllGuidesAsync(Filter, Callback);
				}
			});
	}

} // namespace Modio
