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

#include <string>

namespace Modio
{
	/// @docpublic
	/// @brief Strong type representing a full verbose log for a cook job
	struct CookLog
	{
		/// @docinternal
		/// @brief Default constructor
		CookLog() = default;

		/// @docpublic
		/// @brief Explicit constructor
		/// @param log The log for the cook job
		explicit CookLog(const std::string& log) : InternalLog(log) {}

		/// @docnone
		const std::string& operator*() const
		{
			return InternalLog;
		}

		/// @docnone
		friend bool operator==(const Modio::CookLog& A, const Modio::CookLog& B)
		{
			return A.InternalLog == B.InternalLog;
		}

	private:
		std::string InternalLog;
	};
} // namespace Modio
