/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "base/basic_types.h"

namespace Data {

[[nodiscard]] inline bool DeletedUpTo(
		int64 id,
		int64 topicRootId,
		int64 maxId,
		int64 topMsgId) {
	return (id <= maxId) && (!topMsgId || topicRootId == topMsgId);
}

} // namespace Data
