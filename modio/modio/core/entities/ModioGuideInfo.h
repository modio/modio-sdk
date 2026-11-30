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

#include "modio/core/ModioCoreTypes.h"
#include "modio/core/entities/ModioGameCommunityOptions.h"
#include "modio/core/entities/ModioGameMaturityOptions.h"
#include "modio/core/entities/ModioGameMonetization.h"
#include "modio/core/entities/ModioGameStats.h"
#include "modio/core/entities/ModioIcon.h"
#include "modio/core/entities/ModioLogo.h"
#include "modio/core/entities/ModioModTagOptions.h"
#include "modio/core/entities/ModioPlacement.h"
#include "modio/core/entities/ModioUser.h"

namespace Modio
{

	/// @docpublic
	/// @brief Details about a guide
	struct GuideInfo
	{
		/// @brief Unique Guide ID
		Modio::GuideID GuideID = Modio::GuideID::InvalidGuideID();
		/// @brief ID of associated game
		Modio::GameID GameID = Modio::GameID::InvalidGameID();
		/// @brief Unix timestamp of date guide was registered
		std::int64_t DateAdded = 0;
		/// @brief Unix timestamp of date guide was updated
		std::int64_t DateUpdated = 0;
		/// @brief Unix timestamp of date guide was set live
		std::int64_t DateLive = 0;
		/// @brief Contains media URLs to the logo for the guide
		Modio::Logo Logo {};
		/// @brief User profile of the guide's submitter
		Modio::User GuideSubmittedBy {};
		/// @brief URL for the guide
		std::string URL;
		/// @brief Name of the guide
		std::string Name;
		/// @brief Summary of the guide's content
		std::string Summary;
		/// @brief Description of the guide. Includes HTML.
		std::string GuideDescription;
	};
} // namespace Modio
