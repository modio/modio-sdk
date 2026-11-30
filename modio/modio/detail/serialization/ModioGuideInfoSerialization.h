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

#include "modio/core/entities/ModioGuideInfo.h"
#include "modio/detail/ModioConstants.h"
#include "modio/detail/ModioJsonHelpers.h"
#include "modio/detail/serialization/ModioLogoSerialization.h"
#include "modio/detail/serialization/ModioUserSerialization.h"

namespace Modio
{
	
	/// @docnone
	inline void from_json(const nlohmann::json& Json, Modio::GuideInfo& GuideInfo)
	{
		Detail::ParseSafe(Json, GuideInfo.GuideID, "id");
		Detail::ParseSafe(Json, GuideInfo.GameID, "game_id");
		Detail::ParseSafe(Json, GuideInfo.DateAdded, "date_added");
		Detail::ParseSafe(Json, GuideInfo.DateUpdated, "date_updated");
		Detail::ParseSafe(Json, GuideInfo.DateLive, "date_live");
		Detail::ParseSafe(Json, GuideInfo.Logo, "logo");
		Detail::ParseSafe(Json, GuideInfo.GuideSubmittedBy, "user");
		Detail::ParseSafe(Json, GuideInfo.URL, "url");
		Detail::ParseSafe(Json, GuideInfo.Name, "name");
		Detail::ParseSafe(Json, GuideInfo.Summary, "summary");
		Detail::ParseSafe(Json, GuideInfo.GuideDescription, "description");
		
	}
} // namespace Modio