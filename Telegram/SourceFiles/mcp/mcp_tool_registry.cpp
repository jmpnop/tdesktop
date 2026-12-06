// This file is part of Telegram Desktop MCP integration.
// Extracted from mcp_server_complete.cpp for modular organization.
//
// For license and copyright information please follow this link:
// https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL

#include "mcp_server_includes.h"

namespace MCP {
void Server::registerTools() {
	_tools = {
		// ===== CORE TOOLS (6) =====
		Tool{
			"list_chats",
			"Get a list of all Telegram chats (direct access to local database)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"get_chat_info",
			"Get detailed information about a specific chat",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Telegram chat ID"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"read_messages",
			"Read messages from local database (instant, no API calls!)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Number of messages"},
						{"default", 50}
					}},
					{"before_timestamp", QJsonObject{
						{"type", "integer"},
						{"description", "Get messages before this timestamp"},
						{"default", 0}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_chat_history",
			"Raw server-side history: one page of messages.getHistory carrying the "
				"chat's TRUE total (count) and real media byte sizes. Pages the whole "
				"chat (unlike read_messages, which is local cache only). Use "
				"next_offset_id from the result to page older.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (from list_chats)"}
					}},
					{"offset_id", QJsonObject{
						{"type", "integer"},
						{"description", "Return messages older than this id; 0 = newest"},
						{"default", 0}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Messages per page (max 200)"},
						{"default", 100}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"download_media",
			"Download the media file (document/photo) attached to one message to "
				"disk via the client's own downloader, and return its saved path, "
				"byte size and mime. Complements get_chat_history (which reports "
				"sizes only). Pass out_path for an exact file, or out_dir to keep "
				"the file's Telegram name; a message with no media is an error.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (from list_chats)"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID whose media to download"}
					}},
					{"out_dir", QJsonObject{
						{"type", "string"},
						{"description", "Directory to save into (file keeps its name)"}
					}},
					{"out_path", QJsonObject{
						{"type", "string"},
						{"description", "Exact file path to write (overrides out_dir)"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"get_full_user",
			"Fetch the FULL profile of a user via users.getFullUser: bio/about "
				"text, common-chats count, and the blocked / phone-calls-available "
				"flags. Unlike get_user_info (which reads only cached UserData), this "
				"is a live server round-trip that returns the bio and mutual-chats "
				"count not held in the local cache.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"user_id", QJsonObject{
						{"type", "integer"},
						{"description", "User ID (from list_chats/resolve_username)"}
					}}
				}},
				{"required", QJsonArray{"user_id"}},
			}
		},
		Tool{
			"resolve_phone",
			"Resolve a phone number to a Telegram user via contacts.resolvePhone. "
				"Returns the user's peer id, username and name if the number is on "
				"Telegram and reachable. The number need not be in your contacts, "
				"but privacy settings may hide it (PHONE_NOT_OCCUPIED on no match).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"phone", QJsonObject{
						{"type", "string"},
						{"description", "Phone number, digits only (e.g. 15551234567)"}
					}}
				}},
				{"required", QJsonArray{"phone"}},
			}
		},
		Tool{
			"get_message_views",
			"Read the view and forward counts of channel/broadcast messages via "
				"messages.getMessagesViews (increment=false, so it does NOT count as "
				"a view). Returns per-message views and forwards for the given ids.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat/channel ID (from list_chats)"}
					}},
					{"message_ids", QJsonObject{
						{"type", "array"},
						{"items", QJsonObject{{"type", "integer"}}},
						{"description", "Message IDs whose view counts to read"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_ids"}},
			}
		},
		Tool{
			"get_peer_stories",
			"List the currently-active stories of a peer via stories.getPeerStories: "
				"story id, posted date, caption and pinned/expire flags for each live "
				"story in that peer's story feed.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Peer ID whose stories to read (from list_chats)"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_all_stories",
			"Read the stories feed via stories.getAllStories: the list of peers who "
				"have active stories and, for each, the count of currently-active "
				"stories. The top-level view of everyone's stories you can see.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"send_message",
			"Send a message with full formatting: markdown (parse_mode) or precise "
				"entities (bold/italic/underline/strike/spoiler/code/pre/blockquote/"
				"links/mentions/custom-emoji), plus reply, silent, scheduling and "
				"link-preview control.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"text", QJsonObject{
						{"type", "string"},
						{"description", "Message text (plain, or the source parsed by parse_mode)"}
					}},
					{"parse_mode", QJsonObject{
						{"type", "string"},
						{"description", "Optional 'markdown': **bold** __underline__ *italic* `code` ```pre``` ~~strike~~ ||spoiler|| [text](url). Ignored when 'entities' is given."}
					}},
					{"entities", QJsonObject{
						{"type", "array"},
						{"description", "Optional precise formatting (wins over parse_mode): [{type, offset, length, url?, language?, custom_emoji_id?}]; type in bold|italic|underline|strikethrough|spoiler|code|pre|blockquote|text_link|url|mention|hashtag|custom_emoji."}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}},
					{"schedule_date", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: unix timestamp to send the message later"}
					}},
					{"link_preview", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: false suppresses the web-page link preview"}
					}},
					{"reply_markup", QJsonObject{
						{"type", "object"},
						{"description", "Accepted but NOT sent: inline keyboards require a bot account; reported as ignored on a user session."}
					}}
				}},
				{"required", QJsonArray{"chat_id", "text"}},
			}
		},
		Tool{
			"send_document",
			"Send a local file to a chat as a document, preserving its "
				"bytes and filename. Upload is asynchronous: success means "
				"queued, not delivered.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"file_path", QJsonObject{
						{"type", "string"},
						{"description", "Absolute path to an existing local file"}
					}},
					{"caption", QJsonObject{
						{"type", "string"},
						{"description", "Optional caption (plain, or the source parsed by parse_mode)"}
					}},
					{"parse_mode", QJsonObject{
						{"type", "string"},
						{"description", "Optional 'markdown' for the caption; ignored when 'entities' is given."}
					}},
					{"entities", QJsonObject{
						{"type", "array"},
						{"description", "Optional precise caption formatting (wins over parse_mode): [{type, offset, length, url?, language?, custom_emoji_id?}]."}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}},
					{"schedule_date", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: unix timestamp to send the document later"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "file_path"}},
			}
		},
		Tool{
			"send_video",
			"Send a local video file to a chat as a playable, STREAMABLE video "
				"message (inline preview, scrubbable) — not a document attachment. "
				"Reuses the same chunked upload + size limits as send_document; the "
				"client derives width/height/duration/thumbnail from the file. "
				"Async: success means queued, not delivered.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (Saved Messages = your own user id)"}
					}},
					{"file_path", QJsonObject{
						{"type", "string"},
						{"description", "Absolute path to an existing local video (mp4)"}
					}},
					{"caption", QJsonObject{
						{"type", "string"},
						{"description", "Optional caption (plain, or the source parsed by parse_mode)"}
					}},
					{"supports_streaming", QJsonObject{
						{"type", "boolean"},
						{"description", "Enable progressive playback before full download (default true)"}
					}},
					{"parse_mode", QJsonObject{
						{"type", "string"},
						{"description", "Optional 'markdown' for the caption; ignored when 'entities' is given."}
					}},
					{"entities", QJsonObject{
						{"type", "array"},
						{"description", "Optional precise caption formatting (wins over parse_mode)."}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}},
					{"schedule_date", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: unix timestamp to send the video later"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "file_path"}},
			}
		},
		Tool{
			"send_location",
			"Send a static geographic location (a map pin) to a chat via "
				"messages.sendMedia(inputMediaGeoPoint). Not a live location — a "
				"single point at the given latitude/longitude.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (from list_chats)"}
					}},
					{"latitude", QJsonObject{
						{"type", "number"},
						{"description", "Latitude in decimal degrees"}
					}},
					{"longitude", QJsonObject{
						{"type", "number"},
						{"description", "Longitude in decimal degrees"}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "latitude", "longitude"}},
			}
		},
		Tool{
			"send_venue",
			"Send a named venue (a titled place with an address) to a chat via "
				"messages.sendMedia(inputMediaVenue). Shows a map card with the "
				"title and address rather than a bare pin.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (from list_chats)"}
					}},
					{"latitude", QJsonObject{
						{"type", "number"},
						{"description", "Latitude in decimal degrees"}
					}},
					{"longitude", QJsonObject{
						{"type", "number"},
						{"description", "Longitude in decimal degrees"}
					}},
					{"title", QJsonObject{
						{"type", "string"},
						{"description", "Venue name (e.g. 'Central Park')"}
					}},
					{"address", QJsonObject{
						{"type", "string"},
						{"description", "Street address of the venue"}
					}},
					{"provider", QJsonObject{
						{"type", "string"},
						{"description", "Optional maps provider ('foursquare'/'gplaces')"}
					}},
					{"venue_id", QJsonObject{
						{"type", "string"},
						{"description", "Optional provider-specific venue id"}
					}},
					{"venue_type", QJsonObject{
						{"type", "string"},
						{"description", "Optional provider-specific venue category"}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "latitude", "longitude", "title", "address"}},
			}
		},
		Tool{
			"send_contact",
			"Send a phone contact card to a chat via "
				"messages.sendMedia(inputMediaContact). The recipient sees a "
				"shareable contact with the name and number.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (from list_chats)"}
					}},
					{"phone_number", QJsonObject{
						{"type", "string"},
						{"description", "Contact phone number"}
					}},
					{"first_name", QJsonObject{
						{"type", "string"},
						{"description", "Contact first name"}
					}},
					{"last_name", QJsonObject{
						{"type", "string"},
						{"description", "Optional contact last name"}
					}},
					{"vcard", QJsonObject{
						{"type", "string"},
						{"description", "Optional full vCard string"}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "phone_number", "first_name"}},
			}
		},
		Tool{
			"send_dice",
			"Send an animated dice / dart / basketball / etc. to a chat via "
				"messages.sendMedia(inputMediaDice). The server picks a random "
				"value; the emoji controls which animation plays.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (from list_chats)"}
					}},
					{"emoticon", QJsonObject{
						{"type", "string"},
						{"description", "Dice emoji: dice(default), dart, basketball, football, bowling, slot"}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"send_photo",
			"Send a local image file to a chat as a compressed, viewable PHOTO "
				"(inline preview) — not a document attachment. Same upload path as "
				"send_document but the client renders it as a photo. Async: success "
				"means queued, not delivered.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (Saved Messages = your own user id)"}
					}},
					{"file_path", QJsonObject{
						{"type", "string"},
						{"description", "Absolute path to an existing local image (jpg/png)"}
					}},
					{"caption", QJsonObject{
						{"type", "string"},
						{"description", "Optional caption (plain, or the source parsed by parse_mode)"}
					}},
					{"parse_mode", QJsonObject{
						{"type", "string"},
						{"description", "Optional 'markdown' for the caption; ignored when 'entities' is given."}
					}},
					{"entities", QJsonObject{
						{"type", "array"},
						{"description", "Optional precise caption formatting (wins over parse_mode)."}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}},
					{"schedule_date", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: unix timestamp to send the photo later"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "file_path"}},
			}
		},
		Tool{
			"send_gif",
			"Send a local .gif or short .mp4 to a chat as a looping ANIMATION "
				"(silent, autoplay). Uses the natural-media path; the client renders "
				"it as a gif rather than a plain video. Async: success means queued.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (Saved Messages = your own user id)"}
					}},
					{"file_path", QJsonObject{
						{"type", "string"},
						{"description", "Absolute path to an existing local .gif or short .mp4"}
					}},
					{"caption", QJsonObject{
						{"type", "string"},
						{"description", "Optional caption (plain, or the source parsed by parse_mode)"}
					}},
					{"parse_mode", QJsonObject{
						{"type", "string"},
						{"description", "Optional 'markdown' for the caption; ignored when 'entities' is given."}
					}},
					{"entities", QJsonObject{
						{"type", "array"},
						{"description", "Optional precise caption formatting (wins over parse_mode)."}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}},
					{"schedule_date", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: unix timestamp to send the gif later"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "file_path"}},
			}
		},
		Tool{
			"send_audio",
			"Send a local audio file to a chat as a playable MUSIC message — the "
				"client derives duration/performer/title and plays it inline, not a "
				"bare downloadable file. Async: success means queued.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (Saved Messages = your own user id)"}
					}},
					{"file_path", QJsonObject{
						{"type", "string"},
						{"description", "Absolute path to an existing local audio file (mp3/m4a/flac)"}
					}},
					{"caption", QJsonObject{
						{"type", "string"},
						{"description", "Optional caption (plain, or the source parsed by parse_mode)"}
					}},
					{"parse_mode", QJsonObject{
						{"type", "string"},
						{"description", "Optional 'markdown' for the caption; ignored when 'entities' is given."}
					}},
					{"entities", QJsonObject{
						{"type", "array"},
						{"description", "Optional precise caption formatting (wins over parse_mode)."}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}},
					{"schedule_date", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: unix timestamp to send the audio later"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "file_path"}},
			}
		},
		Tool{
			"send_poll",
			"Create a poll or quiz in a chat via messages.sendMedia(inputMediaPoll). "
				"Give a question and 2+ options; set multiple_choice for multi-select, "
				"or quiz + correct_option (0-based) for a quiz with a single right "
				"answer. Async: success means queued.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (from list_chats)"}
					}},
					{"question", QJsonObject{
						{"type", "string"},
						{"description", "The poll question"}
					}},
					{"options", QJsonObject{
						{"type", "array"},
						{"items", QJsonObject{{"type", "string"}}},
						{"description", "Answer options (2-10 strings)"}
					}},
					{"multiple_choice", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: allow selecting more than one answer"}
					}},
					{"quiz", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: quiz mode (needs correct_option)"}
					}},
					{"correct_option", QJsonObject{
						{"type", "integer"},
						{"description", "Quiz only: 0-based index of the correct answer"}
					}},
					{"public_voters", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: make individual votes visible"}
					}},
					{"close_period", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: seconds until the poll auto-closes (5-600)"}
					}},
					{"solution", QJsonObject{
						{"type", "string"},
						{"description", "Quiz only: explanation shown after answering"}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "question", "options"}},
			}
		},
		Tool{
			"vote_poll",
			"Vote on an existing poll via messages.sendVote. Pass 0-based answer "
				"indices (one for a single-choice poll, several for multiple-choice); "
				"the poll message must be loaded (open the chat or read its history "
				"first). Sending an empty selection retracts a prior vote.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID holding the poll (from list_chats)"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID of the poll"}
					}},
					{"option_indices", QJsonObject{
						{"type", "array"},
						{"items", QJsonObject{{"type", "integer"}}},
						{"description", "0-based answer indices to vote for"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id", "option_indices"}},
			}
		},
		Tool{
			"get_poll_results",
			"Refresh and read a poll's current tallies via messages.getPollResults: "
				"total voters and, per answer, its text, vote count, and whether you "
				"chose it / it is the correct one. The poll message must be loaded.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID holding the poll (from list_chats)"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID of the poll"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"mute_chat",
			"Mute or unmute a chat via account.updateNotifySettings. mute=true "
				"(default) silences it indefinitely; mute=false unmutes; pass "
				"mute_until (unix seconds) to mute until a specific time.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID to mute/unmute (from list_chats)"}
					}},
					{"mute", QJsonObject{
						{"type", "boolean"},
						{"description", "true to mute (default), false to unmute"}
					}},
					{"mute_until", QJsonObject{
						{"type", "integer"},
						{"description", "Optional unix timestamp to mute until (overrides mute)"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_chat_notify_settings",
			"Read a chat's notification settings via account.getNotifySettings: "
				"its mute_until, whether it is currently muted, and the silent / "
				"show_previews flags when set.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (from list_chats)"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"save_draft",
			"Save an unsent text draft in a chat via messages.saveDraft (syncs to "
				"the cloud so it appears in the compose box). Pass an empty text to "
				"clear that chat's draft. Optionally stage it as a reply.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID to draft in (from list_chats)"}
					}},
					{"text", QJsonObject{
						{"type", "string"},
						{"description", "Draft text (empty string clears the draft)"}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: draft as a reply to this message id"}
					}},
					{"no_webpage", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: disable the link preview for the draft"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "text"}},
			}
		},
		Tool{
			"clear_all_drafts",
			"Delete every cloud draft across all chats via "
				"messages.clearAllDrafts. Irreversible.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"get_contacts",
			"List the account's saved contacts via contacts.getContacts: each "
				"contact's user_id, whether it is mutual, and the display name.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"add_contact",
			"Add an already-known user to the saved contacts via "
				"contacts.addContact. The user must be loaded (open it once or "
				"resolve_username/resolve_phone first). Set a first/last name.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"user_id", QJsonObject{
						{"type", "integer"},
						{"description", "User ID to add (from list_chats/resolve_*)"}
					}},
					{"first_name", QJsonObject{
						{"type", "string"},
						{"description", "Contact first name (required)"}
					}},
					{"last_name", QJsonObject{
						{"type", "string"},
						{"description", "Optional contact last name"}
					}},
					{"phone", QJsonObject{
						{"type", "string"},
						{"description", "Optional phone to associate with the contact"}
					}},
					{"share_phone", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: allow the user to see your phone number"}
					}}
				}},
				{"required", QJsonArray{"user_id", "first_name"}},
			}
		},
		Tool{
			"delete_contact",
			"Remove a user from the saved contacts via contacts.deleteContacts. "
				"The user must be loaded (open it once or resolve it first).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"user_id", QJsonObject{
						{"type", "integer"},
						{"description", "User ID to remove from contacts"}
					}}
				}},
				{"required", QJsonArray{"user_id"}},
			}
		},
		Tool{
			"import_contacts",
			"Add a contact by phone number via contacts.importContacts. Resolves "
				"to a Telegram user if the number is registered and reachable under "
				"the target's privacy settings; returns the imported user id(s).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"phone", QJsonObject{
						{"type", "string"},
						{"description", "Phone number, digits only (e.g. 15551234567)"}
					}},
					{"first_name", QJsonObject{
						{"type", "string"},
						{"description", "Contact first name (required)"}
					}},
					{"last_name", QJsonObject{
						{"type", "string"},
						{"description", "Optional contact last name"}
					}}
				}},
				{"required", QJsonArray{"phone", "first_name"}},
			}
		},
		Tool{
			"get_discussion_message",
			"Resolve a channel post to its linked comment thread via "
				"messages.getDiscussionMessage: returns the discussion group's peer "
				"id and the thread's top message id, so you can then read or reply "
				"to the comments there.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Channel ID holding the post (from list_chats)"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "The channel post's message id"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"get_message_read_participants",
			"List who has read a message via messages.getMessageReadParticipants "
				"(available in small groups / channels with read receipts): each "
				"reader's user_id and the time they read it.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (from list_chats)"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID to check read receipts for"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"ban_chat_member",
			"Kick/ban a member from a channel or supergroup via "
				"channels.editBanned (view_messages fully restricted, permanent). "
				"chat_id must be a channel/supergroup; the user must be loaded.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Channel/supergroup ID (from list_chats)"}
					}},
					{"user_id", QJsonObject{
						{"type", "integer"},
						{"description", "User ID to ban (open it once or resolve it first)"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "user_id"}},
			}
		},
		Tool{
			"unban_chat_member",
			"Lift a member's ban/restrictions in a channel or supergroup via "
				"channels.editBanned with empty rights. chat_id must be a "
				"channel/supergroup; the user must be loaded.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Channel/supergroup ID (from list_chats)"}
					}},
					{"user_id", QJsonObject{
						{"type", "integer"},
						{"description", "User ID to unban (open it once or resolve it first)"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "user_id"}},
			}
		},
		Tool{
			"send_bot_start",
			"Send /start to a bot via messages.startBot, optionally in a group and "
				"with a start parameter (deep-link payload). The bot must be loaded "
				"(open it once or resolve it first).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"bot_id", QJsonObject{
						{"type", "integer"},
						{"description", "The bot's user id (from list_chats/resolve_username)"}
					}},
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional group to start the bot in (default: the bot DM)"}
					}},
					{"start_param", QJsonObject{
						{"type", "string"},
						{"description", "Optional deep-link start parameter"}
					}}
				}},
				{"required", QJsonArray{"bot_id"}},
			}
		},
		Tool{
			"get_bot_callback_answer",
			"Press an inline-keyboard button via messages.getBotCallbackAnswer. "
				"Pass the button's callback payload as base64 `data` (the "
				"keyboardButtonCallback bytes). Returns the bot's answer text / "
				"alert flag / url.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID holding the message (from list_chats)"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID carrying the inline keyboard"}
					}},
					{"data", QJsonObject{
						{"type", "string"},
						{"description", "Base64 of the button's callback data bytes"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id", "data"}},
			}
		},
		Tool{
			"get_inline_bot_results",
			"Query an inline bot (e.g. @gif cat) via messages.getInlineBotResults. "
				"Returns a query_id and each result's id + type; feed one to "
				"send_inline_bot_result to post it. The bot must be loaded.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"bot_id", QJsonObject{
						{"type", "integer"},
						{"description", "The inline bot's user id (open it once or resolve it)"}
					}},
					{"query", QJsonObject{
						{"type", "string"},
						{"description", "The inline query text (may be empty)"}
					}},
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional context chat for the query (default: the bot DM)"}
					}},
					{"offset", QJsonObject{
						{"type", "string"},
						{"description", "Optional paging offset (from a prior next_offset)"}
					}}
				}},
				{"required", QJsonArray{"bot_id", "query"}},
			}
		},
		Tool{
			"send_inline_bot_result",
			"Post a chosen inline-bot result into a chat via "
				"messages.sendInlineBotResult. Use the query_id and result_id from "
				"get_inline_bot_results.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID to post into (from list_chats)"}
					}},
					{"query_id", QJsonObject{
						{"type", "integer"},
						{"description", "query_id from get_inline_bot_results"}
					}},
					{"result_id", QJsonObject{
						{"type", "string"},
						{"description", "The chosen result's id from get_inline_bot_results"}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "query_id", "result_id"}},
			}
		},
		Tool{
			"get_pinned_dialogs",
			"List the peer ids currently pinned in the dialog list via "
				"messages.getPinnedDialogs (folder 0 = main list, 1 = archive).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"folder_id", QJsonObject{
						{"type", "integer"},
						{"description", "Folder to read (0 = main, 1 = archive; default 0)"}
					}}
				}},
				{"required", QJsonArray{}},
			}
		},
		Tool{
			"get_user_photos",
			"Read a user's profile-photo history (photo ids + dates) via "
				"photos.getUserPhotos. Paginate with offset / max_id.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"user_id", QJsonObject{
						{"type", "integer"},
						{"description", "User ID whose photos to read (from list_chats)"}
					}},
					{"offset", QJsonObject{
						{"type", "integer"},
						{"description", "Number of photos to skip (default 0)"}
					}},
					{"max_id", QJsonObject{
						{"type", "integer"},
						{"description", "Only photos with id below this (0 = newest; default 0)"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Max photos to return (default 20)"}
					}}
				}},
				{"required", QJsonArray{"user_id"}},
			}
		},
		Tool{
			"get_poll_votes",
			"List who voted on a poll (voter peer ids + dates) via "
				"messages.getPollVotes. The poll message must be loaded. Page with "
				"offset using a prior call's next_offset.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID holding the poll (from list_chats)"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID of the poll"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Max voters to return (default 50)"}
					}},
					{"offset", QJsonObject{
						{"type", "string"},
						{"description", "Optional paging offset (from a prior next_offset)"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"mark_dialog_unread",
			"Mark a chat as unread, or clear that flag, via "
				"messages.markDialogUnread. unread defaults to true.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID to mark (from list_chats)"}
					}},
					{"unread", QJsonObject{
						{"type", "boolean"},
						{"description", "true to mark unread (default), false to clear"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"toggle_dialog_pin",
			"Pin or unpin a chat in the dialog list via "
				"messages.toggleDialogPin. pinned defaults to true.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID to pin/unpin (from list_chats)"}
					}},
					{"pinned", QJsonObject{
						{"type", "boolean"},
						{"description", "true to pin (default), false to unpin"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_message_reactions_list",
			"List who reacted to a message and with which reaction via "
				"messages.getMessageReactionsList (all reactions; page with offset).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID holding the message (from list_chats)"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID to read reactors for"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Max reactors to return (default 50)"}
					}},
					{"offset", QJsonObject{
						{"type", "string"},
						{"description", "Optional paging offset (from a prior next_offset)"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"get_unread_mentions",
			"List unread @mentions in a chat (message ids + dates) via "
				"messages.getUnreadMentions.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID to scan (from list_chats)"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Max messages to return (default 50)"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_unread_reactions",
			"List messages with unread reactions in a chat (ids + dates) via "
				"messages.getUnreadReactions.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID to scan (from list_chats)"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Max messages to return (default 50)"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"send_rich_message",
			"Send a structured rich-article message (Instant-View-style "
				"blocks) to a chat, built and serialized through the client's "
				"own rich-compose path. Async: success means queued.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"blocks", QJsonObject{
						{"type", "array"},
						{"description", "Ordered article blocks. Each is an "
							"object {type, ...}: type 'heading' (with level "
							"1-6), 'paragraph', 'quote' (with pullquote bool), "
							"'code' (with language), or 'divider'. All except "
							"divider need 'text'; each may carry its own "
							"'entities' or 'parse_mode' (overriding the "
							"top-level parse_mode). Media, list and table "
							"blocks are not sendable here."}
					}},
					{"parse_mode", QJsonObject{
						{"type", "string"},
						{"description", "Default formatting for block text "
							"('markdown'); a block's own entities/parse_mode "
							"override it. Code blocks are always literal."}
					}},
					{"reply_to_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: reply to this message id"}
					}},
					{"silent", QJsonObject{
						{"type", "boolean"},
						{"description", "Optional: send without a notification"}
					}},
					{"schedule_date", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: unix timestamp to send later"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "blocks"}},
			}
		},
		Tool{
			"search_messages",
			"Search messages in local database",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"query", QJsonObject{
						{"type", "string"},
						{"description", "Search query"}
					}},
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: limit to specific chat"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"default", 50}, {"description", "Maximum number of results to return."}}}
				}},
				{"required", QJsonArray{"query"}},
			}
		},
		Tool{
			"get_user_info",
			"Get information about a specific user",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"user_id", QJsonObject{
						{"type", "integer"},
						{"description", "User ID"}
					}}
				}},
				{"required", QJsonArray{"user_id"}},
			}
		},

		// ===== ARCHIVE TOOLS (7) =====
		Tool{
			"archive_chat",
			"Archive all messages from a chat to the local database",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID to archive"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Max messages to archive (-1 = all)"},
						{"default", 1000}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"export_chat",
			"Export chat via gradual export (mimics user behavior). Opens export UI panel. Auto-detects resume point from previous export.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"format", QJsonObject{
						{"type", "string"},
						{"enum", QJsonArray{"html", "json"}},
						{"description", "Export format (default: html)"}
					}},
					{"output_path", QJsonObject{
						{"type", "string"},
						{"description", "Output directory path (optional)"}
					}},
					{"resume_from_message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Resume from this message ID. If omitted, auto-detects from previous export."}
					}},
					{"messages_written", QJsonObject{{"type", "integer"}, {"description", "Resume hint: how many messages a previous run already wrote, so the export continues from there instead of starting over."}}},
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_export_status",
			"Get the status of an ongoing or completed chat export",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"list_archived_chats",
			"List all chats that have been archived",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"get_archive_stats",
			"Get statistics about archived data",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"configure_ephemeral_capture",
			"Configure which types of ephemeral messages to capture",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"capture_self_destruct", QJsonObject{
						{"type", "boolean"},
						{"description", "Capture self-destruct messages"},
						{"default", true}
					}},
					{"capture_view_once", QJsonObject{
						{"type", "boolean"},
						{"description", "Capture view-once messages"},
						{"default", true}
					}},
					{"capture_vanishing", QJsonObject{
						{"type", "boolean"},
						{"description", "Capture vanishing messages"},
						{"default", true}
					}}
				}},
			}
		},
		Tool{
			"get_ephemeral_stats",
			"Get statistics about captured ephemeral messages",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"get_ephemeral_messages",
			"Get captured ephemeral messages (self-destruct, view-once, vanishing)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: filter by chat"}
					}},
					{"type", QJsonObject{
						{"type", "string"},
						{"description", "Optional: filter by type (self_destruct, view_once, vanishing)"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Max messages to return"},
						{"default", 50}
					}}
				}},
			}
		},
		Tool{
			"get_welcome_messages",
			"Get a channel's or group's configured welcome messages "
				"(layer 229, real MTProto: ephemeral.getWelcomeMessages).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Channel/group chat ID"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"delete_welcome_message",
			"Delete one welcome message by id from a channel/group "
				"(layer 229: ephemeral.deleteWelcomeMessage).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Channel/group chat ID"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Welcome message id to delete"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"delete_all_welcome_messages",
			"Delete all welcome messages from a channel/group "
				"(layer 229: ephemeral.deleteAllWelcomeMessages).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Channel/group chat ID"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"set_admin_rights",
			"Promote or demote a user's admin rights in a channel/supergroup "
				"(layer 229: channels.editAdmin; supports manage_welcome_messages, "
				"post/edit/delete_stories, manage_direct_messages).",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Channel/supergroup chat ID"}
					}},
					{"user_id", QJsonObject{
						{"type", "integer"},
						{"description", "User to promote/demote"}
					}},
					{"rights", QJsonObject{
						{"type", "object"},
						{"description", "Admin rights, each a boolean: change_info, "
							"post_messages, edit_messages, delete_messages, ban_users, "
							"invite_users, pin_messages, add_admins, anonymous, manage_call, "
							"manage_topics, post_stories, edit_stories, delete_stories, "
							"manage_direct_messages, manage_welcome_messages"}
					}},
					{"rank", QJsonObject{
						{"type", "string"},
						{"description", "Optional custom admin title/rank"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "user_id", "rights"}},
			}
		},
		Tool{
			"get_web_page",
			"Fetch Telegram's web-page preview / Instant-View metadata for a URL "
				"(layer 229: messages.getWebPage). Returns title, site_name, "
				"description, author and whether an Instant-View page exists.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"url", QJsonObject{
						{"type", "string"},
						{"description", "URL to resolve a web-page preview for"}
					}}
				}},
				{"required", QJsonArray{"url"}},
			}
		},
		Tool{
			"get_channel_full",
			"Fetch a channel/supergroup's full server-side info "
				"(layer 229: channels.getFullChannel). Surfaces has_welcome_messages, "
				"paid_messages_available, stargifts_available/count, send_paid_messages_stars.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Channel/supergroup chat ID"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_message_history",
			"Get the git-style version history of a single message: every "
				"version captured, oldest first (created → edited → deleted), "
				"with the content at each point. Requires the archiver running.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID the message belongs to"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "The message's id within the chat"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"get_retention_stats",
			"Aggregate retention counters: total versions kept, distinct "
				"messages tracked, and edits / deletions preserved.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"list_message_history",
			"List messages that have a version chain, latest state first — a "
				"browsable index into get_message_history.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"limit", QJsonObject{
						{"type", "integer"},
						{"default", 50},
						{"description", "Maximum number of tracked messages to return."}
					}}
				}},
			}
		},
		Tool{
			"search_archive",
			"Search archived messages (faster than live search)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"query", QJsonObject{
						{"type", "string"},
						{"description", "Search query"}
					}},
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: limit to chat"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"default", 50}, {"description", "Maximum number of results to return."}}}
				}},
				{"required", QJsonArray{"query"}},
			}
		},
		Tool{
			"purge_archive",
			"Delete old archived messages",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"days_to_keep", QJsonObject{
						{"type", "integer"},
						{"description", "Keep messages newer than N days"}
					}}
				}},
				{"required", QJsonArray{"days_to_keep"}},
			}
		},

		// ===== ANALYTICS TOOLS (8) =====
		Tool{
			"get_message_stats",
			"Get message statistics for a chat",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"period", QJsonObject{
						{"type", "string"},
						{"enum", QJsonArray{"all", "day", "week", "month"}},
						{"default", "all"}, {"description", "Time window to report over, such as day, week or month."}}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_user_activity",
			"Analyze user activity in a chat",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"user_id", QJsonObject{
						{"type", "integer"},
						{"description", "User ID"}
					}},
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: specific chat (0 = all chats)"},
						{"default", 0}
					}}
				}},
				{"required", QJsonArray{"user_id"}},
			}
		},
		Tool{
			"get_chat_activity",
			"Analyze chat activity and trends",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_time_series",
			"Get time series data for visualization",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"granularity", QJsonObject{
						{"type", "string"},
						{"enum", QJsonArray{"hourly", "daily", "weekly", "monthly"}},
						{"default", "daily"}, {"description", "Bucket size for the series, such as hour, day or week."}}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_top_users",
			"Get most active users in a chat",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"default", 10}, {"description", "Maximum number of results to return."}}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"get_top_words",
			"Get most frequently used words in a chat",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"default", 20}, {"description", "Maximum number of results to return."}}}
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"export_analytics",
			"Export analytics data to CSV",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"output_path", QJsonObject{
						{"type", "string"},
						{"description", "Output CSV file path"}
					}},
					{"format", QJsonObject{{"type", "string"}, {"description", "Output format (default json)."}}},
					{"period", QJsonObject{{"type", "string"}, {"description", "Time window to report over, such as week or month."}}},
				}},
				{"required", QJsonArray{"chat_id", "output_path"}},
			}
		},
		Tool{
			"get_trends",
			"Detect activity trends (increasing/decreasing/stable)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"days_back", QJsonObject{{"type", "integer"}, {"description", "How many days back to cover (default 30)."}}},
					{"metric", QJsonObject{{"type", "string"}, {"description", "Which series to trend (default messages)."}}},
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},

		// ===== SEMANTIC SEARCH TOOLS (5) =====
		Tool{
			"semantic_search",
			"Search messages by meaning (AI-powered)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"query", QJsonObject{
						{"type", "string"},
						{"description", "Search query"}
					}},
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: limit to chat"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"default", 10}, {"description", "Maximum number of results to return."}}},
					{"min_similarity", QJsonObject{
						{"type", "number"},
						{"default", 0.7}, {"description", "Minimum similarity score, 0.0 to 1.0; lower returns more, looser matches."}}}
				}},
				{"required", QJsonArray{"query"}},
			}
		},
		Tool{
			"index_messages",
			"Index messages for semantic search",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID to index"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Max messages to index (-1 = all)"},
						{"default", 1000}
					}},
					{"rebuild", QJsonObject{{"type", "boolean"}, {"description", "Rebuild the index from scratch instead of updating it (default false)."}}},
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"detect_topics",
			"Auto-detect conversation topics using clustering",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"num_topics", QJsonObject{
						{"type", "integer"},
						{"default", 5}, {"description", "How many topics to extract."}}},
					{"message_limit", QJsonObject{{"type", "integer"}, {"description", "How many recent messages to analyse (default 500)."}}},
				}},
				{"required", QJsonArray{"chat_id"}},
			}
		},
		Tool{
			"classify_intent",
			"Classify message intent (question/answer/command/etc)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"text", QJsonObject{
						{"type", "string"},
						{"description", "Message text to classify"}
					}}
				}},
				{"required", QJsonArray{"text"}},
			}
		},
		Tool{
			"extract_entities",
			"Extract entities (mentions, URLs, hashtags, commands)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"text", QJsonObject{
						{"type", "string"},
						{"description", "Text to analyze"}
					}}
				}},
				{"required", QJsonArray{"text"}},
			}
		},

		// ===== MESSAGE OPERATIONS (6) =====
		Tool{
			"edit_message",
			"Edit an existing message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID to edit"}
					}},
					{"new_text", QJsonObject{
						{"type", "string"},
						{"description", "New message text"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id", "new_text"}},
			}
		},
		Tool{
			"edit_message_caption",
			"Edit a media message's caption, preserving formatting (entities or parse_mode)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID of the message."}}},
					{"message_id", QJsonObject{{"type", "integer"}, {"description", "ID of the media message whose caption to edit."}}},
					{"caption", QJsonObject{{"type", "string"}, {"description", "New caption text."}}},
					{"parse_mode", QJsonObject{{"type", "string"}, {"description", "markdown or html; applied when entities is omitted."}}},
					{"entities", QJsonObject{{"type", "array"}, {"description", "Explicit MTProto entities; overrides parse_mode."}}},
				}},
				{"required", QJsonArray{"chat_id", "message_id", "caption"}}
			}
		},
		Tool{
			"save_fact_check",
			"Set or edit the fact-check note on a message (fact-check admins only)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID of the message."}}},
					{"message_id", QJsonObject{{"type", "integer"}, {"description", "ID of the message to fact-check."}}},
					{"text", QJsonObject{{"type", "string"}, {"description", "Fact-check note text."}}},
					{"parse_mode", QJsonObject{{"type", "string"}, {"description", "markdown or html; applied when entities is omitted."}}},
					{"entities", QJsonObject{{"type", "array"}, {"description", "Explicit MTProto entities; overrides parse_mode."}}},
				}},
				{"required", QJsonArray{"chat_id", "message_id", "text"}}
			}
		},
		Tool{
			"delete_message",
			"Delete a message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID to delete"}
					}},
					{"revoke", QJsonObject{{"type", "boolean"}, {"description", "Also delete the message for everyone rather than only locally (default true)."}}},
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"forward_message",
			"Forward a message to another chat",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"from_chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Source chat ID"}
					}},
					{"to_chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Destination chat ID"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID to forward"}
					}}
				}},
				{"required", QJsonArray{"from_chat_id", "to_chat_id", "message_id"}},
			}
		},
		Tool{
			"pin_message",
			"Pin a message in a chat",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID to pin"}
					}},
					{"notify", QJsonObject{
						{"type", "boolean"},
						{"default", false}, {"description", "Notify chat members."}}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"unpin_message",
			"Unpin a message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID to unpin"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}},
			}
		},
		Tool{
			"add_reaction",
			"Add a reaction to a message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID"}
					}},
					{"emoji", QJsonObject{
						{"type", "string"},
						{"description", "Emoji reaction"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_id", "emoji"}},
			}
		},

		Tool{
			"rename_chat",
			"Rename a group or channel title",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat/group/channel ID"}
					}},
					{"title", QJsonObject{
						{"type", "string"},
						{"description", "New title"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "title"}},
			}
		},

		// ===== BATCH OPERATIONS (5) =====
		Tool{
			"batch_send",
			"Send messages to multiple chats",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_ids", QJsonObject{
						{"type", "array"},
						{"items", QJsonObject{{"type", "integer"}}},
						{"description", "List of chat IDs"}
					}},
					{"message", QJsonObject{
						{"type", "string"},
						{"description", "Message to send"}
					}}
				}},
				{"required", QJsonArray{"chat_ids", "message"}},
			}
		},
		Tool{
			"batch_delete",
			"Delete multiple messages",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"message_ids", QJsonObject{
						{"type", "array"},
						{"items", QJsonObject{{"type", "integer"}}},
						{"description", "List of message IDs"}
					}},
					{"revoke", QJsonObject{{"type", "boolean"}, {"description", "Also delete the message for everyone rather than only locally (default true)."}}},
				}},
				{"required", QJsonArray{"chat_id", "message_ids"}},
			}
		},
		Tool{
			"batch_forward",
			"Forward multiple messages",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"from_chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Source chat ID"}
					}},
					{"to_chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Destination chat ID"}
					}},
					{"message_ids", QJsonObject{
						{"type", "array"},
						{"items", QJsonObject{{"type", "integer"}}},
						{"description", "List of message IDs"}
					}}
				}},
				{"required", QJsonArray{"from_chat_id", "to_chat_id", "message_ids"}},
			}
		},
		Tool{
			"batch_pin",
			"Pin multiple messages",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"message_ids", QJsonObject{
						{"type", "array"},
						{"items", QJsonObject{{"type", "integer"}}},
						{"description", "List of message IDs"}
					}},
					{"notify", QJsonObject{{"type", "boolean"}, {"description", "Notify chat members (default false)."}}},
				}},
				{"required", QJsonArray{"chat_id", "message_ids"}},
			}
		},
		Tool{
			"batch_reaction",
			"Add reactions to multiple messages",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"message_ids", QJsonObject{
						{"type", "array"},
						{"items", QJsonObject{{"type", "integer"}}},
						{"description", "List of message IDs"}
					}},
					{"emoji", QJsonObject{
						{"type", "string"},
						{"description", "Emoji reaction"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "message_ids", "emoji"}},
			}
		},

		// ===== SCHEDULER TOOLS (4) =====
		Tool{
			"schedule_message",
			"Schedule a message for future delivery",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID"}
					}},
					{"text", QJsonObject{
						{"type", "string"},
						{"description", "Message text"}
					}},
					{"schedule_type", QJsonObject{
						{"type", "string"},
						{"enum", QJsonArray{"once", "recurring", "delayed"}},
						{"description", "Schedule type"}
					}},
					{"when", QJsonObject{
						{"type", "string"},
						{"description", "ISO datetime or delay in seconds"}
					}},
					{"pattern", QJsonObject{
						{"type", "string"},
						{"enum", QJsonArray{"hourly", "daily", "weekly", "monthly"}},
						{"description", "Recurrence pattern (for recurring)"}
					}}
				}},
				{"required", QJsonArray{"chat_id", "text", "schedule_type", "when"}},
			}
		},
		Tool{
			"cancel_scheduled",
			"Cancel a scheduled message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"schedule_id", QJsonObject{
						{"type", "integer"},
						{"description", "Schedule ID to cancel"}
					}}
				}},
				{"required", QJsonArray{"schedule_id"}},
			}
		},
		Tool{
			"list_scheduled",
			"List all scheduled messages",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Optional: filter by chat"}
					}}
				}},
			}
		},
		Tool{
			"update_scheduled",
			"Update a scheduled message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"schedule_id", QJsonObject{
						{"type", "integer"},
						{"description", "Schedule ID"}
					}},
					{"new_text", QJsonObject{
						{"type", "string"},
						{"description", "New message text"}
					}},
					{"new_pattern", QJsonObject{{"type", "string"}, {"description", "Replacement recurrence pattern for the schedule."}}},
					{"new_time", QJsonObject{{"type", "string"}, {"description", "Replacement time for the schedule."}}},
				}},
				{"required", QJsonArray{"schedule_id", "new_text"}},
			}
		},

		// ===== SYSTEM TOOLS (4) =====
		Tool{
			"get_cache_stats",
			"Get cache statistics",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"get_server_info",
			"Get MCP server information and capabilities",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},
		Tool{
			"get_audit_log",
			"Get audit log entries",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"limit", QJsonObject{
						{"type", "integer"},
						{"default", 50}, {"description", "Maximum number of results to return."}}},
					{"event_type", QJsonObject{
						{"type", "string"},
						{"description", "Filter by event type"}
					}}
				}},
			}
		},
		Tool{
			"health_check",
			"Check server health status",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}},
			}
		},

		// ===== VOICE TOOLS (2) =====
		Tool{
			"transcribe_voice",
			"Transcribe a voice message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Voice message ID"}
					}},
					{"audio_path", QJsonObject{
						{"type", "string"},
						{"description", "Path to audio file"}
					}}
				}},
				{"required", QJsonArray{"audio_path"}},
			}
		},
		Tool{
			"get_transcription",
			"Get stored transcription for a message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"message_id", QJsonObject{
						{"type", "integer"},
						{"description", "Message ID"}
					}}
				}},
				{"required", QJsonArray{"message_id"}},
			}
		},

		// ===== BOT FRAMEWORK TOOLS (8) =====
		Tool{
			"list_bots",
			"List all registered bots",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"include_disabled", QJsonObject{
						{"type", "boolean"},
						{"description", "Include disabled bots"},
						{"default", false}
					}}
				}}
			}
		},
		Tool{
			"get_bot_info",
			"Get detailed information about a bot",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"bot_id", QJsonObject{
						{"type", "string"},
						{"description", "Bot identifier"}
					}}
				}},
				{"required", QJsonArray{"bot_id"}}
			}
		},
		Tool{
			"start_bot",
			"Start a registered bot",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"bot_id", QJsonObject{
						{"type", "string"},
						{"description", "Bot identifier"}
					}}
				}},
				{"required", QJsonArray{"bot_id"}}
			}
		},
		Tool{
			"stop_bot",
			"Stop a running bot",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"bot_id", QJsonObject{
						{"type", "string"},
						{"description", "Bot identifier"}
					}}
				}},
				{"required", QJsonArray{"bot_id"}}
			}
		},
		Tool{
			"configure_bot",
			"Update bot configuration",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"bot_id", QJsonObject{
						{"type", "string"},
						{"description", "Bot identifier"}
					}},
					{"config", QJsonObject{
						{"type", "object"},
						{"description", "Bot configuration (JSON object)"}
					}}
				}},
				{"required", QJsonArray{"bot_id", "config"}}
			}
		},
		Tool{
			"get_bot_stats",
			"Get performance statistics for a bot",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"bot_id", QJsonObject{
						{"type", "string"},
						{"description", "Bot identifier"}
					}}
				}},
				{"required", QJsonArray{"bot_id"}}
			}
		},
		Tool{
			"send_bot_command",
			"Send a command to a specific bot",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"bot_id", QJsonObject{
						{"type", "string"},
						{"description", "Bot identifier"}
					}},
					{"command", QJsonObject{
						{"type", "string"},
						{"description", "Command name"}
					}},
					{"args", QJsonObject{
						{"type", "object"},
						{"description", "Command arguments (JSON object)"}
					}}
				}},
				{"required", QJsonArray{"bot_id", "command"}}
			}
		},
		Tool{
			"get_bot_suggestions",
			"Get suggestions offered by bots",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{
						{"type", "integer"},
						{"description", "Chat ID (optional)"}
					}},
					{"limit", QJsonObject{
						{"type", "integer"},
						{"description", "Maximum number of suggestions"},
						{"default", 10}
					}}
				}}
			}
		},

		// ===== PREMIUM EQUIVALENT FEATURES (17 tools) =====

		// Voice-to-Text (local Whisper) - 2 tools
		Tool{
			"transcribe_voice_message",
			"Transcribe a voice message using local Whisper AI",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
					{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID"}}},
					{"language", QJsonObject{{"type", "string"}, {"description", "Language code (auto-detect if empty)"}, {"default", "auto"}}}
				}},
				{"required", QJsonArray{"chat_id", "message_id"}}
			}
		},
		Tool{
			"get_transcription_status",
			"Get status of a transcription job",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"transcription_id", QJsonObject{{"type", "string"}, {"description", "Transcription job ID"}}},
					{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message this applies to."}}},
				}},
				{"required", QJsonArray{"transcription_id"}}
			}
		},

		// Translation (local) - 3 tools
		Tool{
			"translate_messages",
			"Translate messages using local AI translation",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
					{"message_id", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Message IDs to translate"}}},
					{"target_language", QJsonObject{{"type", "string"}, {"description", "Target language code"}}},
					{"source_language", QJsonObject{{"type", "string"}, {"description", "Language of the source text; auto detects it."}}},
				}},
				{"required", QJsonArray{"chat_id", "message_id", "target_language"}}
			}
		},
		Tool{
			"auto_translate_chat",
			"Enable/disable automatic translation for a chat",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
					{"target_language", QJsonObject{{"type", "string"}, {"description", "Target language"}}},
					{"enabled", QJsonObject{{"type", "boolean"}, {"description", "Enable or disable"}}}
				}},
				{"required", QJsonArray{"chat_id", "target_language", "enabled"}}
			}
		},
		Tool{
			"get_translation_languages",
			"Get available translation languages",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},

		// Message Tags - 4 tools
		Tool{
			"tag_message",
			"Add a tag to a message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
					{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID"}}},
					{"tag", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "Tags to add"}}},
					{"color", QJsonObject{{"type", "string"}, {"description", "Tag colour as a hex string (default #3390ec)."}}},
				}},
				{"required", QJsonArray{"chat_id", "message_id", "tag"}}
			}
		},
		Tool{
			"get_tagged_messages",
			"Get messages with specific tags",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"tag", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "Tags to filter by"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"default", 50}, {"description", "Maximum number of results to return."}}}
				}},
				{"required", QJsonArray{"tag"}}
			}
		},
		Tool{
			"list_tags",
			"List all tags with usage counts",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
					{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message this applies to."}}},
				}}}
		},
		Tool{
			"delete_tag",
			"Delete a tag from all messages",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"tag", QJsonObject{{"type", "string"}, {"description", "Tag to delete"}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
					{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message this applies to."}}},
				}},
				{"required", QJsonArray{"tag"}}
			}
		},

		// Ad Filtering - 2 tools
		Tool{
			"configure_ad_filter",
			"Configure ad filtering settings",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"enabled", QJsonObject{{"type", "boolean"}, {"description", "Turn the feature on or off (default true)."}}},
					{"exclude_chats", QJsonObject{{"type", "array"}, {"description", "Chat ids to exempt, as an array."}}},
					{"keywords", QJsonObject{{"type", "array"}, {"description", "Keywords to match, as an array of strings."}}},
				}}
			}
		},
		Tool{
			"get_filtered_ads",
			"Get aggregate ad-filter statistics (counts, not the individual ads)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
				}}
			}
		},

		// Chat Rules Engine - 4 tools
		Tool{
			"create_chat_rule",
			"Create an auto-management rule for chats",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"rule_name", QJsonObject{{"type", "string"}, {"description", "Rule name"}}},
					{"conditions", QJsonObject{{"type", "object"}, {"description", "Conditions JSON"}}},
					{"actions", QJsonObject{{"type", "object"}, {"description", "Actions JSON"}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
					{"rule_type", QJsonObject{{"type", "string"}, {"description", "Kind of rule to create."}}},
				}},
				{"required", QJsonArray{"rule_name", "conditions", "actions"}}
			}
		},
		Tool{
			"list_chat_rules",
			"List all chat management rules",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
				}}}
		},
		Tool{
			"execute_chat_rules",
			"Manually execute chat rules",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
					{"test_message", QJsonObject{{"type", "string"}, {"description", "Message text to run the rules against, for testing."}}},
				}}}
		},
		Tool{
			"delete_chat_rule",
			"Delete a chat rule",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"rule_id", QJsonObject{{"type", "integer"}, {"description", "Rule ID"}}},
					{"rule_name", QJsonObject{{"type", "string"}, {"description", "Name identifying the rule."}}},
				}},
				{"required", QJsonArray{"rule_id"}}
			}
		},

		// Local Task Management - 2 tools
		Tool{
			"create_task",
			"Create a task/todo item",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"title", QJsonObject{{"type", "string"}, {"description", "Task title"}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Associated chat ID"}}},
					{"message_id", QJsonObject{{"type", "integer"}, {"description", "Associated message ID"}}},
					{"due_date", QJsonObject{{"type", "integer"}, {"description", "Due date (Unix timestamp)"}}},
					{"priority", QJsonObject{{"type", "integer"}, {"description", "Priority; higher is more urgent."}}},
				}},
				{"required", QJsonArray{"title"}}
			}
		},
		Tool{
			"list_tasks",
			"List tasks with optional filtering",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"status", QJsonObject{{"type", "string"}, {"description", "Filter by status (pending, completed)"}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Filter by chat"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of results to return (default 50)."}}},
				}}
			}
		},

		// ===== BUSINESS EQUIVALENT FEATURES (36 tools) =====

		// Quick Replies - 5 tools
		Tool{
			"create_quick_reply",
			"Create a quick reply template",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"shortcut", QJsonObject{{"type", "string"}, {"description", "Shortcut command (e.g., /hello)"}}},
					{"text", QJsonObject{{"type", "string"}, {"description", "Reply text"}}},
					{"category", QJsonObject{{"type", "string"}, {"description", "Category for organization"}}}
				}},
				{"required", QJsonArray{"shortcut", "text"}}
			}
		},
		Tool{
			"list_quick_replies",
			"List all quick replies",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"category", QJsonObject{{"type", "string"}, {"description", "Filter by category"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of results to return (default 50)."}}},
				}}
			}
		},
		Tool{
			"send_quick_reply",
			"Send a quick reply to a chat",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
					{"shortcut", QJsonObject{{"type", "string"}, {"description", "Quick reply shortcut"}}}
				}},
				{"required", QJsonArray{"chat_id", "shortcut"}}
			}
		},
		Tool{
			"edit_quick_reply",
			"Edit an existing quick reply",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"id", QJsonObject{{"type", "integer"}, {"description", "Quick reply ID"}}},
					{"shortcut", QJsonObject{{"type", "string"}, {"description", "Shortcut name identifying the quick reply."}}},
					{"text", QJsonObject{{"type", "string"}, {"description", "Replacement text for the quick reply."}}},
					{"category", QJsonObject{{"type", "string"}, {"description", "Category the quick reply is filed under."}}}
				}},
				{"required", QJsonArray{"id"}}
			}
		},
		Tool{
			"delete_quick_reply",
			"Delete a quick reply",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"id", QJsonObject{{"type", "integer"}, {"description", "Quick reply ID"}}}
				}},
				{"required", QJsonArray{"id"}}
			}
		},

		// Greeting Messages - 4 tools
		Tool{
			"configure_greeting",
			"Configure automatic greeting message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"enabled", QJsonObject{{"type", "boolean"}, {"description", "Turn the greeting message on or off."}}},
					{"message", QJsonObject{{"type", "string"}, {"description", "Greeting message text"}}},
					{"delay_seconds", QJsonObject{{"type", "integer"}, {"default", 0}, {"description", "How long to wait before sending."}}},
					{"trigger_chats", QJsonObject{{"type", "array"}, {"description", "Chat ids this applies to, as an array."}}},
				}},
				{"required", QJsonArray{"enabled", "message"}}
			}
		},
		Tool{
			"get_greeting_config",
			"Get current greeting configuration",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"test_greeting",
			"Test the greeting message (send to yourself)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
				}}}
		},
		Tool{
			"get_greeting_stats",
			"Get greeting message statistics",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},

		// Away Messages - 5 tools
		Tool{
			"configure_away_message",
			"Configure automatic away message",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"enabled", QJsonObject{{"type", "boolean"}, {"description", "Turn the away message on or off."}}},
					{"message", QJsonObject{{"type", "string"}, {"description", "Away message text"}}},
					{"start_time", QJsonObject{{"type", "integer"}, {"description", "Start time (Unix)"}}},
					{"end_time", QJsonObject{{"type", "integer"}, {"description", "End time (Unix)"}}}
				}},
				{"required", QJsonArray{"enabled", "message"}}
			}
		},
		Tool{
			"get_away_config",
			"Get current away configuration",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"set_away_now",
			"Enable away mode immediately",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"message", QJsonObject{{"type", "string"}, {"description", "Away message"}}},
				}},
				{"required", QJsonArray{"message"}}
			}
		},
		Tool{
			"disable_away",
			"Disable away mode",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_away_stats",
			"Get away message statistics",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},

		// Business Hours - 3 tools
		Tool{
			"set_business_hours",
			"Set business hours schedule",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"schedule", QJsonObject{{"type", "array"}, {"description", "Array of day schedules"}}},
					{"timezone", QJsonObject{{"type", "string"}, {"default", "UTC"}, {"description", "IANA timezone name, such as Europe/Berlin."}}}
				}},
				{"required", QJsonArray{"schedule"}}
			}
		},
		Tool{
			"get_business_hours",
			"Get business hours configuration",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"is_open_now",
			"Check if currently within business hours",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},

		// Business Location - 2 tools
		Tool{
			"set_business_location",
			"Set business location",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"address", QJsonObject{{"type", "string"}, {"description", "Street address"}}},
					{"latitude", QJsonObject{{"type", "number"}, {"description", "Latitude in decimal degrees."}}},
					{"longitude", QJsonObject{{"type", "number"}, {"description", "Longitude in decimal degrees."}}}
				}},
				{"required", QJsonArray{"address"}}
			}
		},
		Tool{
			"get_business_location",
			"Get business location",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},

		// AI Chatbot - 7 tools
		Tool{
			"configure_ai_chatbot",
			"Configure the chatbot that auto-replies AS YOU in allowlisted chats using local oMLX; only named settings change",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"name", QJsonObject{{"type", "string"}, {"description", "Name for this chatbot."}}},
				{"personality", QJsonObject{{"type", "string"}, {"description", "Persona the replies are written in."}}},
				{"response_style", QJsonObject{{"type", "string"}, {"description", "Reply length and tone."}}},
				{"trigger_keywords", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "Reply only to messages containing one of these; empty replies to every message in allowlisted chats."}}},
				{"omlx_url", QJsonObject{{"type", "string"}, {"description", "Base URL of your local oMLX server, e.g. http://127.0.0.1:PORT. Required before it can run."}}},
				{"model", QJsonObject{{"type", "string"}, {"description", "oMLX model id; omit to let oMLX pick."}}},
				{"cooldown_seconds", QJsonObject{{"type", "integer"}, {"description", "Minimum seconds between replies in one chat (default 60)."}}},
				{"max_replies_per_hour", QJsonObject{{"type", "integer"}, {"description", "Cap on replies per hour across all chats (default 20)."}}}
			}}}
		},
		Tool{
			"get_chatbot_config",
			"Chatbot settings: active, allowlisted chats, oMLX URL and model, keywords, limits",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"pause_chatbot",
			"Stop the chatbot from auto-replying as you; settings are kept",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"resume_chatbot",
			"Let the chatbot auto-reply AS YOU again, only in allowlisted chats; needs omlx_url",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"set_chatbot_prompt",
			"Set the persona the chatbot's replies are written in",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"prompt", QJsonObject{{"type", "string"}, {"description", "Persona / system prompt."}}}
			}}, {"required", QJsonArray{"prompt"}}}
		},
		Tool{
			"get_chatbot_stats",
			"Replies the chatbot actually sent as you: counts, last hour, and the most recent ones",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"limit", QJsonObject{{"type", "integer"}, {"description", "Recent replies to list (default 20, max 200)."}}}
			}}}
		},
		Tool{
			"train_chatbot",
			"Add example exchanges; up to 10 are placed in each prompt as few-shot examples (no fine-tuning)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"training_data", QJsonObject{{"type", "array"}, {"description", "Array of {input, output} examples."}}},
				{"category", QJsonObject{{"type", "string"}, {"description", "Label stored with these examples (default general)."}}}
			}}, {"required", QJsonArray{"training_data"}}}
		},
		Tool{
			"set_chatbot_chats",
			"Add or remove chats the chatbot may auto-reply in as you; it replies nowhere else",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"add_chat_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Chats to allow."}}},
				{"remove_chat_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Chats to remove."}}}
			}}}
		},

		// AI Voice (TTS) - 5 tools
		Tool{
			"configure_voice_persona",
			"Configure AI voice settings for TTS",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"name", QJsonObject{{"type", "string"}, {"description", "Persona name"}}},
					{"voice_id", QJsonObject{{"type", "string"}, {"description", "Voice ID"}}},
					{"pitch", QJsonObject{{"type", "number"}, {"description", "Voice pitch adjustment; 0 leaves it unmodified."}}},
					{"speed", QJsonObject{{"type", "number"}, {"description", "Speech rate multiplier; 1.0 is normal speed."}}},
				}},
				{"required", QJsonArray{"name", "voice_id"}}
			}
		},
		Tool{
			"generate_voice_message",
			"Generate a voice message from text",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"text", QJsonObject{{"type", "string"}, {"description", "Text to speak"}}},
					{"pitch", QJsonObject{{"type", "number"}, {"description", "Voice pitch adjustment; 0 leaves it unmodified."}}},
					{"speed", QJsonObject{{"type", "number"}, {"description", "Speech rate multiplier; 1.0 is normal speed."}}},
					{"voice", QJsonObject{{"type", "string"}, {"description", "Voice to speak with."}}},
				}},
				{"required", QJsonArray{"text"}}
			}
		},
		Tool{
			"send_voice_reply",
			"Generate and send a voice reply",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
					{"text", QJsonObject{{"type", "string"}, {"description", "Text to speak"}}},
					{"persona", QJsonObject{{"type", "string"}, {"description", "Named voice persona to speak with."}}},
				}},
				{"required", QJsonArray{"chat_id", "text"}}
			}
		},
		Tool{
			"list_voice_presets",
			"List available voice presets",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"clone_voice",
			"Clone a voice from audio sample",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"name", QJsonObject{{"type", "string"}, {"description", "Clone name"}}},
					{"audio_path", QJsonObject{{"type", "string"}, {"description", "Path to audio sample"}}},
					{"audio_sample", QJsonObject{{"type", "string"}, {"description", "Path to an audio file to clone the voice from."}}},
				}},
				{"required", QJsonArray{"name", "audio_path"}}
			}
		},

		// AI Video Circles (TTV) - 5 tools
		Tool{
			"configure_video_avatar",
			"Configure AI video avatar settings",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"name", QJsonObject{{"type", "string"}, {"description", "Avatar name"}}},
					{"file_path", QJsonObject{{"type", "string"}, {"description", "Avatar image/video path"}}},
				}},
				{"required", QJsonArray{"name", "file_path"}}
			}
		},
		Tool{
			"generate_video_circle",
			"Generate a video circle from text",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"text", QJsonObject{{"type", "string"}, {"description", "Text to speak"}}},
					{"preset", QJsonObject{{"type", "string"}, {"description", "Avatar preset name"}}},
					{"speed", QJsonObject{{"type", "number"}, {"description", "Speech rate multiplier; 1.0 is normal speed."}}},
					{"voice", QJsonObject{{"type", "string"}, {"description", "Voice to speak with."}}},
				}},
				{"required", QJsonArray{"text"}}
			}
		},
		Tool{
			"send_video_reply",
			"Generate and send a video circle reply",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
					{"text", QJsonObject{{"type", "string"}, {"description", "Text to speak"}}},
					{"preset", QJsonObject{{"type", "string"}, {"description", "Named preset controlling the output style (default default)."}}},
					{"speed", QJsonObject{{"type", "number"}, {"description", "Speech rate multiplier; 1.0 is normal speed."}}},
					{"voice", QJsonObject{{"type", "string"}, {"description", "Voice to speak with."}}},
				}},
				{"required", QJsonArray{"chat_id", "text"}}
			}
		},
		Tool{
			"upload_avatar_source",
			"Upload a new avatar source image/video",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"name", QJsonObject{{"type", "string"}, {"description", "Avatar name"}}},
					{"file_path", QJsonObject{{"type", "string"}, {"description", "Path to source file"}}}
				}},
				{"required", QJsonArray{"name", "file_path"}}
			}
		},
		Tool{
			"list_avatar_presets",
			"List available avatar presets",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},

		// ===== WALLET FEATURES (32 tools) =====

		// Balance & Analytics - 4 tools
		Tool{
			"get_wallet_balance",
			"Get current Stars/TON wallet balance",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_balance_history",
			"Get balance history over time",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"days", QJsonObject{{"type", "integer"}, {"default", 30}, {"description", "How many days back to cover."}}}
				}}
			}
		},
		Tool{
			"get_spending_analytics",
			"Get spending analytics breakdown",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"period", QJsonObject{{"type", "string"}, {"description", "day, week, month, year"}}}
				}}
			}
		},
		Tool{
			"get_income_analytics",
			"Get income analytics breakdown",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"period", QJsonObject{{"type", "string"}, {"description", "day, week, month, year"}}}
				}}
			}
		},

		// Transactions - 4 tools
		Tool{
			"get_transactions",
			"Get transaction history",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"limit", QJsonObject{{"type", "integer"}, {"default", 50}, {"description", "Maximum number of results to return."}}},
					{"type", QJsonObject{{"type", "string"}, {"description", "Filter by type"}}}
				}}
			}
		},
		Tool{
			"get_transaction_details",
			"Get details of a specific transaction",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"transaction_id", QJsonObject{{"type", "string"}, {"description", "Transaction ID"}}}
				}},
				{"required", QJsonArray{"transaction_id"}}
			}
		},
		Tool{
			"export_transactions",
			"Export transactions to file",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"format", QJsonObject{{"type", "string"}, {"description", "csv, json"}}},
					{"start_date", QJsonObject{{"type", "integer"}, {"description", "Start of the range, as a Unix timestamp."}}},
					{"end_date", QJsonObject{{"type", "integer"}, {"description", "End of the range, as a Unix timestamp."}}}
				}},
				{"required", QJsonArray{"format"}}
			}
		},
		Tool{
			"search_transactions",
			"Search transactions",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"query", QJsonObject{{"type", "string"}, {"description", "Search query"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"default", 50}, {"description", "Maximum number of results to return."}}},
					{"category", QJsonObject{{"type", "string"}, {"description", "Restrict results to one marketplace category; omit for all categories."}}},
				}},
				{"required", QJsonArray{"query"}}
			}
		},

		// Gifts - 4 tools
		Tool{
			"list_gifts",
			"List the Telegram star gift catalog (same as list_star_gifts; received gifts are in get_profile_gifts)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"resale_only", QJsonObject{{"type", "boolean"}, {"description", "Only gifts with unique versions on resale (usable as list_marketplace gift_id)"}}}
				}}
			}
		},
		Tool{
			"get_gift_details",
			"Get details of a specific gift",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"slug", QJsonObject{{"type", "integer"}, {"description", "Gift ID"}}}
				}},
				{"required", QJsonArray{"slug"}}
			}
		},
		Tool{
			"get_gift_analytics",
			"Get reaction analytics (this returns reaction data, not gift data)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
					{"period", QJsonObject{{"type", "string"}, {"description", "Time window to report over, such as week or month."}}},
				}}}
		},
		Tool{
			"send_stars",
			"Send Stars to a user. NOT POSSIBLE: Telegram has no user-to-user star transfer, so this always reports failure. send_gift, which the recipient converts, is the nearest route -- a different operation, not an equivalent transfer.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"recipient_id", QJsonObject{{"type", "integer"}, {"description", "Recipient user ID"}}},
					{"amount", QJsonObject{{"type", "integer"}, {"description", "Number of Stars"}}},
					{"message", QJsonObject{{"type", "string"}, {"description", "Optional message"}}}
				}},
				{"required", QJsonArray{"recipient_id", "amount"}}
			}
		},

		// Subscriptions - 3 tools
		Tool{
			"list_subscriptions",
			"List active subscriptions",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_subscription_alerts",
			"Get subscription renewal alerts",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"cancel_subscription",
			"Cancel a subscription",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"subscription_id", QJsonObject{{"type", "string"}, {"description", "Subscription ID"}}},
					{"channel_id", QJsonObject{{"type", "integer"}, {"description", "Channel this applies to."}}},
				}},
				{"required", QJsonArray{"subscription_id"}}
			}
		},

		// Monetization - 5 tools
		Tool{
			"get_channel_earnings",
			"Get earnings for a channel",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"channel_id", QJsonObject{{"type", "integer"}, {"description", "Channel ID"}}}
				}},
				{"required", QJsonArray{"channel_id"}}
			}
		},
		Tool{
			"get_all_channels_earnings",
			"Get earnings for all channels",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_earnings_chart",
			"Get earnings chart data",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"days", QJsonObject{{"type", "integer"}, {"description", "How many days back to cover (default 30)."}}},
				}}
			}
		},
		Tool{
			"get_reaction_stats",
			"Get star reaction statistics",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"period", QJsonObject{{"type", "string"}, {"description", "Time window to report over, such as week or month."}}},
				}}
			}
		},
		Tool{
			"get_paid_content_earnings",
			"Get paid content earnings",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
				}}
			}
		},

		// Giveaways - 3 tools
		Tool{
			"get_giveaway_options",
			"Get giveaway configuration options",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"list_giveaways",
			"List active and past giveaways",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"status", QJsonObject{{"type", "string"}, {"description", "active, completed, all"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of results to return (default 50)."}}},
				}}
			}
		},
		Tool{
			"get_giveaway_stats",
			"Get giveaway statistics",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"giveaway_id", QJsonObject{{"type", "integer"}, {"description", "Giveaway ID"}}}
				}},
				{"required", QJsonArray{"giveaway_id"}}
			}
		},

		// Advanced Wallet - 4 tools
		Tool{
			"get_topup_options",
			"Get available top-up options",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_star_rating",
			"Get user's star rating/level",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_withdrawal_status",
			"Get withdrawal status and options",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"create_crypto_payment",
			"Read the app's TON wallet (action get_address|get_balance|get_history); send and wallet creation are refused (use the in-app wallet)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"action", QJsonObject{{"type", "string"}, {"description", "get_address, get_balance or get_history (read-only); send/create_wallet/import_wallet are refused. Default send."}}},
					{"amount", QJsonObject{{"type", "number"}, {"description", "Amount in TON (echoed back by the refused send action)."}}},
					{"currency", QJsonObject{{"type", "string"}, {"description", "Currency; only TON is meaningful."}}},
					{"comment", QJsonObject{{"type", "string"}, {"description", "Comment attached to the transfer."}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of history entries to return (default 20)."}}},
					{"recipient", QJsonObject{{"type", "string"}, {"description", "Destination wallet address (echoed back by the refused send action)."}}},
				}},
				{"required", QJsonArray{}}
			}
		},
		Tool{
			"get_sensitive_content_setting",
			"Read whether sensitive (18+) media display is enabled, and whether it can be changed",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"set_sensitive_content_enabled",
			"Enable or disable display of sensitive (18+) media for this account",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"enabled", QJsonObject{{"type", "boolean"}, {"description", "true to show sensitive content, false to hide it."}}},
				}},
				{"required", QJsonArray{"enabled"}}
			}
		},
		Tool{
			"get_connected_websites",
			"List websites you have logged into via Telegram (Telegram Login), with their access details",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"disconnect_website",
			"Revoke a website's Telegram Login access by its hash from get_connected_websites",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"hash", QJsonObject{{"type", "string"}, {"description", "The website hash (as a string) from get_connected_websites."}}},
				}},
				{"required", QJsonArray{"hash"}}
			}
		},
		Tool{
			"get_2fa_status",
			"Report whether a 2FA cloud password, recovery email, or login email is set (read-only)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_account_self_destruct",
			"Get the account self-destruct timer (days of inactivity before deletion)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"set_account_self_destruct",
			"Set the account self-destruct timer (days of inactivity before the account is deleted)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"days", QJsonObject{{"type", "integer"}, {"description", "Days of inactivity before deletion (e.g. 30, 90, 180, 365)."}}},
				}},
				{"required", QJsonArray{"days"}}
			}
		},
		Tool{
			"terminate_all_other_sessions",
			"Log out all other active sessions (devices) except this one",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_global_privacy",
			"Read account-wide privacy settings (archive-and-mute new, hide read marks, require premium to DM, etc.)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"connect_business_bot",
			"Connect a Telegram Business bot to your account (or change its access): which chats it handles and what it may do",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"bot_id", QJsonObject{{"type", "integer"}, {"description", "User id of the bot."}}},
				{"mode", QJsonObject{{"type", "string"}, {"description", "all_except (default): every chat except the listed ones; only: just the listed ones."}}},
				{"chat_types", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "new_chats, existing_chats, contacts, non_contacts; excluded in all_except mode, included in only mode."}}},
				{"user_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Users excluded (all_except) or included (only)."}}},
				{"exclude_user_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "In only mode: users to leave out of the included chat types."}}},
				{"permissions", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "reply, mark_read, delete_sent, delete_received, edit_name, edit_bio, edit_profile_photo, edit_username, view_gifts, sell_gifts, gift_settings, transfer_gifts, transfer_stars, manage_stories. Default: reply, mark_read."}}}
			}}, {"required", QJsonArray{"bot_id"}}}
		},
		Tool{
			"disconnect_business_bot",
			"Disconnect a Telegram Business bot from your account",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"bot_id", QJsonObject{{"type", "integer"}, {"description", "User id of the connected bot (see get_connected_bots)."}}}
			}}, {"required", QJsonArray{"bot_id"}}}
		},
		Tool{
			"set_global_privacy",
			"Change account-wide privacy settings; only the named settings change",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"archive_and_mute_new_noncontact_peers", QJsonObject{{"type", "boolean"}, {"description", "Archive and mute new chats from non-contacts."}}},
				{"keep_archived_unmuted", QJsonObject{{"type", "boolean"}, {"description", "Keep unmuted archived chats in the archive when a message arrives."}}},
				{"keep_archived_folders", QJsonObject{{"type", "boolean"}, {"description", "Keep archived chats from folders in the archive when a message arrives."}}},
				{"hide_read_marks", QJsonObject{{"type", "boolean"}, {"description", "Hide read times (and stop seeing others')."}}},
				{"new_noncontact_peers_require_premium", QJsonObject{{"type", "boolean"}, {"description", "Only Premium non-contacts may message you."}}},
				{"display_gifts_button", QJsonObject{{"type", "boolean"}, {"description", "Show the gift button in the message field of your chats."}}},
				{"noncontact_peers_paid_stars", QJsonObject{{"type", "integer"}, {"description", "Stars non-contacts pay per message; 0 turns it off."}}}
			}}}
		},
		Tool{
			"set_privacy",
			"Set one privacy rule: a base option plus allow/deny exceptions for users, group members, Premium users and bots",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"key", QJsonObject{{"type", "string"}, {"description", "One of: last_seen, profile_photo, phone_number, added_by_phone, forwards, calls, calls_p2p, invites, voice_messages, about, birthday, gifts_auto_save, no_paid_messages, saved_music."}}},
				{"rule", QJsonObject{{"type", "string"}, {"description", "everybody, contacts, close_friends or nobody."}}},
				{"allow_user_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Users always allowed."}}},
				{"disallow_user_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Users never allowed."}}},
				{"allow_chat_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Groups whose members are always allowed."}}},
				{"disallow_chat_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Groups whose members are never allowed."}}},
				{"allow_premium", QJsonObject{{"type", "boolean"}, {"description", "Always allow Premium users."}}},
				{"allow_bots", QJsonObject{{"type", "boolean"}, {"description", "Always allow mini apps and bots."}}},
				{"disallow_bots", QJsonObject{{"type", "boolean"}, {"description", "Never allow mini apps and bots."}}}
			}}, {"required", QJsonArray{"key", "rule"}}}
		},
		Tool{
			"process_join_request",
			"Approve or decline a user's pending request to join a channel or group",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel or group ID."}}},
					{"user_id", QJsonObject{{"type", "integer"}, {"description", "User whose join request to process."}}},
					{"approve", QJsonObject{{"type", "boolean"}, {"description", "true to approve, false to decline."}}},
				}},
				{"required", QJsonArray{"chat_id", "user_id"}}
			}
		},
		Tool{
			"delete_invite_link",
			"Delete an exported invite link from a channel or group",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel or group ID."}}},
					{"link", QJsonObject{{"type", "string"}, {"description", "The invite link URL to delete."}}},
				}},
				{"required", QJsonArray{"chat_id", "link"}}
			}
		},
		Tool{
			"get_recommended_channels",
			"List channels similar/recommended for a channel (or global recommendations if chat_id omitted)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel ID to get similar channels for; omit for global recommendations."}}},
				}},
				{"required", QJsonArray{}}
			}
		},
		Tool{
			"search_peers",
			"Search Telegram globally for users and channels by name or username",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"query", QJsonObject{{"type", "string"}, {"description", "Name or username to search for."}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum results to return (default 20, max 50)."}}},
				}},
				{"required", QJsonArray{"query"}}
			}
		},
		Tool{
			"get_connected_bots",
			"List business bots connected to this account (Telegram Business)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"create_invite_link",
			"Create an additional invite link for a channel or group you administer",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel or group ID."}}},
					{"title", QJsonObject{{"type", "string"}, {"description", "Label shown to admins only."}}},
					{"expire_date", QJsonObject{{"type", "integer"}, {"description", "Unix time the link stops working; omit for no expiry."}}},
					{"usage_limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of joins; omit for unlimited. Not allowed with request_needed."}}},
					{"request_needed", QJsonObject{{"type", "boolean"}, {"description", "Joins via this link need admin approval (see list_join_requests)."}}},
				}},
				{"required", QJsonArray{"chat_id"}}
			}
		},
		Tool{
			"edit_invite_link",
			"Change an invite link's title, expiry, usage limit or approval requirement; omitted fields keep their value",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel or group ID."}}},
					{"link", QJsonObject{{"type", "string"}, {"description", "The invite link URL to edit."}}},
					{"title", QJsonObject{{"type", "string"}, {"description", "New label; empty string clears it."}}},
					{"expire_date", QJsonObject{{"type", "integer"}, {"description", "New expiry as Unix time; 0 removes the expiry."}}},
					{"usage_limit", QJsonObject{{"type", "integer"}, {"description", "New join limit; 0 removes the limit."}}},
					{"request_needed", QJsonObject{{"type", "boolean"}, {"description", "Whether joins need admin approval."}}},
				}},
				{"required", QJsonArray{"chat_id", "link"}}
			}
		},
		Tool{
			"revoke_invite_link",
			"Revoke an invite link so it stops working (irreversible); revoking the primary link returns its replacement",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel or group ID."}}},
					{"link", QJsonObject{{"type", "string"}, {"description", "The invite link URL to revoke."}}},
				}},
				{"required", QJsonArray{"chat_id", "link"}}
			}
		},
		Tool{
			"list_invite_links",
			"List invite links of a channel or group created by an admin (yourself by default)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel or group ID."}}},
					{"admin_id", QJsonObject{{"type", "integer"}, {"description", "Admin whose links to list; omit for your own."}}},
					{"revoked", QJsonObject{{"type", "boolean"}, {"description", "List revoked links instead of active ones."}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Page size (default 50, max 100)."}}},
					{"offset_date", QJsonObject{{"type", "integer"}, {"description", "next_offset_date from the previous page."}}},
					{"offset_link", QJsonObject{{"type", "string"}, {"description", "next_offset_link from the previous page."}}},
				}},
				{"required", QJsonArray{"chat_id"}}
			}
		},
		Tool{
			"list_join_requests",
			"List pending requests to join a channel or group; approve or decline them with process_join_request",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel or group ID."}}},
					{"link", QJsonObject{{"type", "string"}, {"description", "Only requests that came through this invite link."}}},
					{"query", QJsonObject{{"type", "string"}, {"description", "Filter requesters by name or username."}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Page size (default 50, max 100)."}}},
					{"offset_date", QJsonObject{{"type", "integer"}, {"description", "next_offset_date from the previous page."}}},
					{"offset_user_id", QJsonObject{{"type", "integer"}, {"description", "next_offset_user_id from the previous page."}}},
				}},
				{"required", QJsonArray{"chat_id"}}
			}
		},
		Tool{
			"create_forum_topic",
			"Create a topic in a forum supergroup; returns its topic_id",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Forum supergroup ID."}}},
					{"title", QJsonObject{{"type", "string"}, {"description", "Topic title."}}},
					{"icon_color", QJsonObject{{"type", "integer"}, {"description", "Icon color as 0xRRGGBB; omit to let Telegram choose."}}},
					{"icon_emoji_id", QJsonObject{{"type", "string"}, {"description", "Custom emoji document ID for the icon (Premium)."}}},
				}},
				{"required", QJsonArray{"chat_id", "title"}}
			}
		},
		Tool{
			"edit_forum_topic",
			"Rename a forum topic, change its icon, close/reopen it, or hide/show the General topic; omitted fields keep their value",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Forum supergroup ID."}}},
					{"topic_id", QJsonObject{{"type", "integer"}, {"description", "Topic ID (from list_topics)."}}},
					{"title", QJsonObject{{"type", "string"}, {"description", "New title."}}},
					{"icon_emoji_id", QJsonObject{{"type", "string"}, {"description", "New custom emoji icon ID; 0 removes it."}}},
					{"closed", QJsonObject{{"type", "boolean"}, {"description", "true closes the topic to new messages, false reopens it."}}},
					{"hidden", QJsonObject{{"type", "boolean"}, {"description", "General topic only: hide or show it."}}},
				}},
				{"required", QJsonArray{"chat_id", "topic_id"}}
			}
		},
		Tool{
			"pin_forum_topic",
			"Pin or unpin a topic at the top of a forum",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Forum supergroup ID."}}},
					{"topic_id", QJsonObject{{"type", "integer"}, {"description", "Topic ID (from list_topics)."}}},
					{"pinned", QJsonObject{{"type", "boolean"}, {"description", "true to pin (default), false to unpin."}}},
				}},
				{"required", QJsonArray{"chat_id", "topic_id"}}
			}
		},
		Tool{
			"delete_forum_topic",
			"Delete a forum topic and all of its messages for everyone (irreversible)",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Forum supergroup ID."}}},
					{"topic_id", QJsonObject{{"type", "integer"}, {"description", "Topic ID (from list_topics); the General topic cannot be deleted."}}},
				}},
				{"required", QJsonArray{"chat_id", "topic_id"}}
			}
		},
		Tool{
			"set_chat_photo",
			"Set the photo of a group or channel you can edit, from an image file on this machine",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Group or channel ID."}}},
					{"path", QJsonObject{{"type", "string"}, {"description", "Absolute path to a JPEG/PNG/WebP image."}}},
				}},
				{"required", QJsonArray{"chat_id", "path"}}
			}
		},
		Tool{
			"get_boosts_status",
			"Boost level, boost counts, progress to the next level and the boost link of a channel or group",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel or group ID."}}},
				}},
				{"required", QJsonArray{"chat_id"}}
			}
		},
		Tool{
			"list_usernames",
			"List all usernames of your account, a channel, supergroup or bot, including collectible (Fragment) ones and whether each is active",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Optional: a channel, supergroup or bot you own; omit for your own account."}}}
			}}}
		},
		Tool{
			"toggle_username",
			"Show or hide one of the usernames (collectible ones included) on your account, a channel, supergroup or bot",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Optional: a channel, supergroup or bot you own; omit for your own account."}}},
				{"username", QJsonObject{{"type", "string"}, {"description", "Username without the @."}}},
				{"active", QJsonObject{{"type", "boolean"}, {"description", "true to show it (default), false to hide it."}}}
			}}, {"required", QJsonArray{"username"}}}
		},
		Tool{
			"reorder_usernames",
			"Set the order in which the active usernames are shown",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Optional: a channel, supergroup or bot you own; omit for your own account."}}},
				{"order", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "Active usernames, without @, in display order."}}}
			}}, {"required", QJsonArray{"order"}}}
		},

		Tool{
			"get_active_call",
			"The call and voice chat this client is in right now, with state, mute and duration; null when there is none",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_group_call_info",
			"Title, participant count, recording, schedule and join settings of a chat's voice or video chat",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Group or channel ID that has the voice or video chat."}}}
			}}, {"required", QJsonArray{"chat_id"}}}
		},
		Tool{
			"get_group_call_participants",
			"Participants of a chat's voice or video chat, with mute, video and raised-hand state; paged",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Group or channel ID that has the voice or video chat."}}},
				{"limit", QJsonObject{{"type", "integer"}, {"description", "Max participants (default 100, max 500)."}}},
				{"offset", QJsonObject{{"type", "string"}, {"description", "next_offset from the previous page."}}}
			}}, {"required", QJsonArray{"chat_id"}}}
		},
		Tool{
			"export_group_call_invite",
			"Get an invite link to a chat's voice chat, as listener or as speaker",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Group or channel ID that has the voice or video chat."}}},
				{"can_self_unmute", QJsonObject{{"type", "boolean"}, {"description", "true for a speaker link that lets joiners unmute themselves."}}}
			}}, {"required", QJsonArray{"chat_id"}}}
		},
		Tool{
			"get_group_call_rtmp_url",
			"RTMP server URL and stream key for broadcasting into a chat's live stream from an external encoder",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Group or channel ID you can stream to."}}},
				{"revoke", QJsonObject{{"type", "boolean"}, {"description", "true to issue a new stream key; the old one stops working."}}}
			}}, {"required", QJsonArray{"chat_id"}}}
		},

		Tool{
			"report_peer",
			"Report a user, group or channel to Telegram moderators",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID."}}},
				{"reason", QJsonObject{{"type", "string"}, {"description", "spam, violence, pornography, child_abuse, copyright, geo_irrelevant, fake, illegal_drugs, personal_details or other."}}},
				{"comment", QJsonObject{{"type", "string"}, {"description", "Optional details for the moderators."}}}
			}}, {"required", QJsonArray{"chat_id", "reason"}}}
		},
		Tool{
			"report_messages",
			"Report messages to Telegram moderators; answers with the next menu step until it reports",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID."}}},
				{"message_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Messages to report."}}},
				{"option", QJsonObject{{"type", "string"}, {"description", "Option value from the previous answer; omit on the first call."}}},
				{"comment", QJsonObject{{"type", "string"}, {"description", "Comment, when the previous answer asked for one."}}}
			}}, {"required", QJsonArray{"chat_id", "message_ids"}}}
		},
		Tool{
			"fave_sticker",
			"Add the sticker in a message to your favorite stickers, or remove it",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID."}}},
				{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID."}}},
				{"unfave", QJsonObject{{"type", "boolean"}, {"description", "true to remove it from favorites."}}}
			}}, {"required", QJsonArray{"chat_id", "message_id"}}}
		},
		Tool{
			"save_gif",
			"Save the GIF in a message to your saved GIFs, or remove it",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID."}}},
				{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID."}}},
				{"unsave", QJsonObject{{"type", "boolean"}, {"description", "true to remove it from saved GIFs."}}}
			}}, {"required", QJsonArray{"chat_id", "message_id"}}}
		},
		Tool{
			"send_todo_list",
			"Send a to-do list (checklist) message",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID."}}},
				{"title", QJsonObject{{"type", "string"}, {"description", "List title."}}},
				{"tasks", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "Task texts, in order."}}},
				{"others_can_append", QJsonObject{{"type", "boolean"}, {"description", "Let other members add tasks."}}},
				{"others_can_complete", QJsonObject{{"type", "boolean"}, {"description", "Let other members tick tasks."}}},
				{"reply_to_message_id", QJsonObject{{"type", "integer"}, {"description", "Optional message to reply to."}}},
				{"silent", QJsonObject{{"type", "boolean"}, {"description", "Send without notification."}}}
			}}, {"required", QJsonArray{"chat_id", "title", "tasks"}}}
		},
		Tool{
			"get_todo_list",
			"Read a to-do list message: tasks with ids, who completed each and when",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID."}}},
				{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID."}}}
			}}, {"required", QJsonArray{"chat_id", "message_id"}}}
		},
		Tool{
			"toggle_todo_tasks",
			"Mark tasks of a to-do list done or not done",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID."}}},
				{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID."}}},
				{"completed_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Task ids to mark done."}}},
				{"incompleted_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Task ids to mark not done."}}}
			}}, {"required", QJsonArray{"chat_id", "message_id"}}}
		},
		Tool{
			"append_todo_tasks",
			"Add tasks to an existing to-do list",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID."}}},
				{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID."}}},
				{"tasks", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "Task texts, in order."}}}
			}}, {"required", QJsonArray{"chat_id", "message_id", "tasks"}}}
		},

		// Budget & Reporting - 5 tools
		Tool{
			"set_wallet_budget",
			"Set spending budget for a category",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"daily_limit", QJsonObject{{"type", "number"}, {"description", "Daily spending cap; 0 means no limit."}}},
					{"monthly_limit", QJsonObject{{"type", "number"}, {"description", "Monthly spending cap; 0 means no limit."}}},
					{"weekly_limit", QJsonObject{{"type", "number"}, {"description", "Weekly spending cap; 0 means no limit."}}},
				}},
				{"required", QJsonArray{}}
			}
		},
		Tool{
			"get_budget_status",
			"Get budget status for a category",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"category", QJsonObject{{"type", "string"}, {"description", "Category name"}}}
				}},
				{"required", QJsonArray{"category"}}
			}
		},
		Tool{
			"configure_wallet_alerts",
			"Configure wallet spending alerts",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"threshold", QJsonObject{{"type", "number"}, {"description", "Alert threshold, interpreted according to type."}}},
					{"type", QJsonObject{{"type", "string"}, {"description", "How threshold is read: percentage or absolute."}}},
				}}
			}
		},
		Tool{
			"generate_financial_report",
			"Generate a financial report",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"period", QJsonObject{{"type", "string"}, {"description", "Time window to report over, such as day, week or month (default month)."}}},
				}},
				{"required", QJsonArray{}}
			}
		},
		Tool{
			"get_tax_summary",
			"Get tax summary for earnings",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"year", QJsonObject{{"type", "integer"}, {"description", "Tax year"}}}
				}},
				{"required", QJsonArray{"year"}}
			}
		},

		// ===== STARS FEATURES (45 tools) =====

		// Star Gifts Management - 8 tools
		Tool{
			"list_star_gifts",
			"List the Telegram star gift catalog: gift_id, title, price, limited supply and resale availability",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"resale_only", QJsonObject{{"type", "boolean"}, {"description", "Only gifts with unique versions on resale (usable as list_marketplace gift_id)"}}}
				}}
			}
		},
		Tool{
			"get_star_gift_details",
			"Get recorded price history for a gift type",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_type", QJsonObject{{"type", "integer"}, {"description", "Gift ID"}}},
					{"days", QJsonObject{{"type", "integer"}, {"description", "How many days back to cover."}}},
				}},
				{"required", QJsonArray{"gift_type"}}
			}
		},
		Tool{
			"get_unique_gift_analytics",
			"Get analytics for unique/collectible gifts",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_type", QJsonObject{{"type", "integer"}, {"description", "Gift ID"}}}
				}},
				{"required", QJsonArray{"gift_type"}}
			}
		},
		Tool{
			"get_collectibles_portfolio",
			"Get user's collectibles portfolio",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"send_star_gift",
			"Send a star gift to a user",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"recipient_id", QJsonObject{{"type", "integer"}, {"description", "Recipient user ID"}}},
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "Gift type ID from list_star_gifts (64-bit; pass the decimal string)"}}},
					{"message", QJsonObject{{"type", "string"}, {"description", "Optional message"}}},
					{"anonymous", QJsonObject{{"type", "boolean"}, {"description", "Hide the sender's identity from the recipient."}}},
					{"stars_amount", QJsonObject{{"type", "integer"}, {"description", "Amount in Telegram Stars."}}},
				}},
				{"required", QJsonArray{"recipient_id", "gift_id"}}
			}
		},
		Tool{
			"get_gift_transfer_history",
			"Get transfer history for a gift",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "Gift type ID from list_star_gifts (64-bit; pass the decimal string)"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of results to return (default 50)."}}},
				}},
				{"required", QJsonArray{}}
			}
		},
		Tool{
			"get_upgrade_options",
			"Get upgrade options for a gift",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "Gift type ID from list_star_gifts (64-bit; pass the decimal string)"}}}
				}},
				{"required", QJsonArray{"gift_id"}}
			}
		},
		Tool{
			"transfer_gift",
			"Transfer a gift to another user",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "Saved gift to transfer: its msg_id, or a unique gift slug"}}},
					{"recipient_id", QJsonObject{{"type", "integer"}, {"description", "Recipient user ID"}}}
				}},
				{"required", QJsonArray{"gift_id", "recipient_id"}}
			}
		},

		// Gift Collections - 3 tools
		Tool{
			"list_gift_collections",
			"List available gift collections",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_collection_details",
			"Get details of a collection",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"collection_id", QJsonObject{{"type", "integer"}, {"description", "Collection ID"}}}
				}},
				{"required", QJsonArray{"collection_id"}}
			}
		},
		Tool{
			"get_collection_completion",
			"Get collection completion status",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"collection_id", QJsonObject{{"type", "integer"}, {"description", "Collection ID"}}}
				}},
				{"required", QJsonArray{"collection_id"}}
			}
		},

		// Auctions - 5 tools
		//
		// The first three are pass-throughs to list_auctions,
		// get_auction_status and place_bid. They are kept so existing callers
		// keep working; prefer the names they delegate to.
		Tool{
			"list_active_auctions",
			"List the star-gift auctions Telegram currently has running. Alias for list_auctions.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{}}
			}
		},
		Tool{
			"get_auction_details",
			"Get the live state of one star-gift auction. Alias for get_auction_status.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "ID of the gift being auctioned -- an auction is identified by its gift. (64-bit; pass the decimal string)"}}}
				}},
				{"required", QJsonArray{"gift_id"}}
			}
		},
		Tool{
			"get_auction_alerts",
			"Get the auction alerts configured on this client. These are local reminders only -- Telegram does not know about them.",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"place_auction_bid",
			"Place a bid on a star-gift auction. NOT IMPLEMENTED -- alias for place_bid, which always reports failure.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "ID of the gift being auctioned -- an auction is identified by its gift. (64-bit; pass the decimal string)"}}},
					{"bid_amount", QJsonObject{{"type", "integer"}, {"description", "Bid amount in stars."}}}
				}},
				{"required", QJsonArray{"gift_id", "bid_amount"}}
			}
		},
		Tool{
			"get_auction_history",
			"List the gifts a finished star-gift auction handed out, with the winning bid, round and position for each.",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "ID of the auctioned gift whose results to fetch. (64-bit; pass the decimal string)"}}},
				}},
				{"required", QJsonArray{"gift_id"}}}
		},

		// Marketplace - 5 tools
		Tool{
			"browse_gift_marketplace",
			"Browse the copies of one star gift currently offered for resale. Alias for list_marketplace.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "Gift type whose resale listings to browse. (64-bit; pass the decimal string)"}}},
					{"sort_by", QJsonObject{{"type", "string"}, {"description", "Order results by asking price (\"price\") or issue number (\"num\"); anything else leaves Telegram's default order."}}},
					{"offset", QJsonObject{{"type", "string"}, {"description", "Opaque paging cursor from a previous call's next_offset; omit for the first page."}}},
					{"currency", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"stars", "ton"}}, {"description", "Only copies priced in this currency; omit for both."}}},
					{"fragment_only", QJsonObject{{"type", "boolean"}, {"description", "Only copies listed on Fragment (on-chain)."}, {"default", false}}},
					{"limit", QJsonObject{{"type", "integer"}, {"default", 50}, {"description", "Maximum number of results to return."}}}
				}},
				{"required", QJsonArray{"gift_id"}}
			}
		},
		Tool{
			"get_market_trends",
			"Get marketplace trends",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"days", QJsonObject{{"type", "integer"}, {"description", "How many days back to cover (default 7)."}}},
					{"gift_type", QJsonObject{{"type", "string"}, {"description", "Restrict to one kind of gift."}}},
				}}
			}
		},
		Tool{
			"list_gift_for_sale",
			"Offer one of your star gifts for resale at a given price. Identify the gift by slug or by msg_id -- one of the two is required.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"slug", QJsonObject{{"type", "string"}, {"description", "Slug of the unique gift being offered. Use this or msg_id."}}},
					{"msg_id", QJsonObject{{"type", "integer"}, {"description", "Message ID of the saved gift in your profile. Use this or slug."}}},
					{"price", QJsonObject{{"type", "integer"}, {"description", "Asking price in stars. Zero takes it off sale, the same as delist_gift."}}},
				}},
				{"required", QJsonArray{"price"}}
			}
		},
		Tool{
			"update_listing",
			"Update a marketplace listing",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"slug", QJsonObject{{"type", "integer"}, {"description", "Listing ID"}}},
					{"price", QJsonObject{{"type", "number"}, {"description", "New price"}}},
					{"msg_id", QJsonObject{{"type", "integer"}, {"description", "Message id of the saved gift being relisted; an alternative to slug."}}},
				}},
				{"required", QJsonArray{"slug", "price"}}
			}
		},
		Tool{
			"cancel_listing",
			"Take one of your star gifts off resale. Alias for delist_gift.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"slug", QJsonObject{{"type", "string"}, {"description", "Slug of the unique gift to take off sale. Use this or msg_id."}}},
					{"msg_id", QJsonObject{{"type", "integer"}, {"description", "Message ID of the saved gift in your profile. Use this or slug."}}}
				}}
			}
		},

		// Star Reactions - 3 tools
		Tool{
			"get_star_reactions_received",
			"Get star reactions received",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
				}}
			}
		},
		Tool{
			"get_star_reactions_sent",
			"Get star reactions sent",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
				}}
			}
		},
		Tool{
			"get_top_supporters",
			"Get top supporters by star reactions",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"limit", QJsonObject{{"type", "integer"}, {"default", 10}, {"description", "Maximum number of results to return."}}}
				}}
			}
		},

		// Paid Content - 4 tools
		Tool{
			"get_paid_messages_stats",
			"Get paid messages statistics",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"configure_paid_messages",
			"Configure paid message settings",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"enabled", QJsonObject{{"type", "boolean"}, {"description", "Turn paid messages on or off for the chat."}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
					{"price", QJsonObject{{"type", "integer"}, {"description", "Price in Telegram Stars."}}},
				}}
			}
		},
		Tool{
			"get_paid_media_stats",
			"Get paid media statistics",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_unlocked_content",
			"Get list of unlocked paid content",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
				}}
			}
		},

		// Mini Apps - 3 tools
		Tool{
			"get_miniapp_spending",
			"Stars you spent in mini apps (bots), totalled per app from your real Stars history",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"miniapp_id", QJsonObject{{"type", "integer"}, {"description", "Bot user id; omit for all mini apps."}}},
				{"max_pages", QJsonObject{{"type", "integer"}, {"description", "Pages of 100 Stars transactions to scan (default 5, max 20)."}}}
			}}}
		},
		Tool{
			"get_miniapp_history",
			"Your Stars transactions with mini apps (bots): payments, refunds, subscriptions",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"miniapp_id", QJsonObject{{"type", "integer"}, {"description", "Bot user id; omit for all mini apps."}}},
				{"max_pages", QJsonObject{{"type", "integer"}, {"description", "Pages of 100 Stars transactions to scan (default 5, max 20)."}}}
			}}}
		},
		Tool{
			"set_miniapp_budget",
			"Set a local Stars cap for one mini app; approve_miniapp_spend refuses payments over it (Telegram itself has no per-app budget)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"miniapp_id", QJsonObject{{"type", "integer"}, {"description", "Bot user id."}}},
				{"amount", QJsonObject{{"type", "number"}, {"description", "Cap in Stars; 0 removes it."}}}
			}}, {"required", QJsonArray{"miniapp_id", "amount"}}}
		},

		// Star Rating - 3 tools
		Tool{
			"get_star_rating_details",
			"Get detailed star rating breakdown",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_rating_history",
			"Get rating history over time",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"days", QJsonObject{{"type", "integer"}, {"default", 30}, {"description", "How many days back to cover."}}}
				}}
			}
		},
		Tool{
			"simulate_rating_change",
			"Simulate how actions affect rating",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"additional_reactions", QJsonObject{{"type", "integer"}, {"description", "Hypothetical extra reactions to simulate (default 1)."}}},
					{"additional_stars", QJsonObject{{"type", "integer"}, {"description", "Hypothetical extra stars to simulate."}}},
				}},
				{"required", QJsonArray{}}
			}
		},

		// Profile Display - 4 tools
		Tool{
			"get_profile_gifts",
			"Get gifts displayed on profile",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"update_gift_display",
			"Update gift display settings",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"msg_ids", QJsonObject{{"type", "integer"}, {"description", "Message ids of the gifts whose display is being changed."}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
				}},
				{"required", QJsonArray{"msg_ids"}}
			}
		},
		Tool{
			"reorder_profile_gifts",
			"Reorder gifts on profile",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"collection_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Ordered list of gift IDs"}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
				}},
				{"required", QJsonArray{"collection_ids"}}
			}
		},
		Tool{
			"toggle_gift_notifications",
			"Toggle gift notifications",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"enabled", QJsonObject{{"type", "boolean"}, {"description", "Turn gift notifications on or off."}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
				}},
				{"required", QJsonArray{"enabled"}}
			}
		},

		// AI & Analytics - 7 tools
		Tool{
			"get_gift_investment_advice",
			"Get AI investment advice for gifts",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
				}}
			}
		},
		Tool{
			"backtest_strategy",
			"Backtest a gift investment strategy",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"strategy", QJsonObject{{"type", "object"}, {"description", "Strategy parameters"}}},
					{"days", QJsonObject{{"type", "integer"}, {"description", "How many days back to cover (default 30)."}}},
					{"gift_type", QJsonObject{{"type", "string"}, {"description", "Restrict to one kind of gift."}}},
					{"initial_investment", QJsonObject{{"type", "number"}, {"description", "Starting capital for the simulation, in stars (default 1000)."}}},
				}},
				{"required", QJsonArray{"strategy"}}
			}
		},
		Tool{
			"get_portfolio_performance",
			"Get portfolio performance metrics",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"create_price_alert",
			"Create a price alert for a gift",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_type", QJsonObject{{"type", "integer"}, {"description", "Gift ID"}}},
					{"target_price", QJsonObject{{"type", "number"}, {"description", "Target price"}}},
					{"direction", QJsonObject{{"type", "string"}, {"description", "above or below"}}}
				}},
				{"required", QJsonArray{"gift_type", "target_price"}}
			}
		},
		Tool{
			"create_auction_alert",
			"Create an auction alert",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"auction_id", QJsonObject{{"type", "integer"}, {"description", "Gift ID"}}},
					{"price_threshold", QJsonObject{{"type", "number"}, {"description", "Maximum bid"}}},
				}},
				{"required", QJsonArray{"auction_id", "price_threshold"}}
			}
		},
		Tool{
			"get_fragment_listings",
			"Browse the copies of one star gift currently offered for resale. Alias for list_marketplace; pass fragment_only: true for copies listed on Fragment.",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "Gift type whose resale listings to browse. (64-bit; pass the decimal string)"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"default", 50}, {"description", "Maximum number of results to return."}}},
					{"offset", QJsonObject{{"type", "string"}, {"description", "Opaque paging cursor from a previous call's next_offset; omit for the first page."}}},
					{"sort_by", QJsonObject{{"type", "string"}, {"description", "Order results by asking price (\"price\") or issue number (\"num\"); anything else leaves Telegram's default order."}}},
					{"currency", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"stars", "ton"}}, {"description", "Only copies priced in this currency; omit for both."}}},
					{"fragment_only", QJsonObject{{"type", "boolean"}, {"description", "Only copies listed on Fragment (on-chain)."}, {"default", false}}},
				}},
				{"required", QJsonArray{"gift_id"}}
			}
		},
		Tool{
			"export_portfolio_report",
			"Export portfolio report",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"format", QJsonObject{{"type", "string"}, {"description", "pdf, csv, json"}}}
				}},
				{"required", QJsonArray{"format"}}
			}
		},

		// ===== GRADUAL EXPORT TOOLS (9) =====
		Tool{
			"start_gradual_export",
			"Start gradual/covert export of a chat with natural timing patterns to avoid detection",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID to export"}}},
					{"min_delay_ms", QJsonObject{{"type", "integer"}, {"description", "Min delay between batches (ms)"}, {"default", 3000}}},
					{"max_delay_ms", QJsonObject{{"type", "integer"}, {"description", "Max delay between batches (ms)"}, {"default", 15000}}},
					{"min_batch_size", QJsonObject{{"type", "integer"}, {"description", "Min messages per batch"}, {"default", 10}}},
					{"max_batch_size", QJsonObject{{"type", "integer"}, {"description", "Max messages per batch"}, {"default", 50}}},
					{"export_format", QJsonObject{{"type", "string"}, {"description", "html, markdown, or both"}, {"default", "html"}}},
					{"export_path", QJsonObject{{"type", "string"}, {"description", "Output directory path"}}}
				}},
				{"required", QJsonArray{"chat_id"}}
			}
		},
		Tool{
			"get_gradual_export_status",
			"Get status of current gradual export operation",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"pause_gradual_export",
			"Pause the current gradual export",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"resume_gradual_export",
			"Resume a paused gradual export",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"cancel_gradual_export",
			"Cancel the current gradual export",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_gradual_export_config",
			"Get current gradual export configuration",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"set_gradual_export_config",
			"Set gradual export configuration parameters",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
				}}
			}
		},
		Tool{
			"queue_gradual_export",
			"Add a chat to the gradual export queue",
			QJsonObject{
				{"type", "object"},
				{"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID to queue"}}},
				}},
				{"required", QJsonArray{"chat_id"}}
			}
		},
		Tool{
			"get_gradual_export_queue",
			"Get list of chats in the gradual export queue",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},


	};

	// ============================================================
	// DELETED ACCOUNT ARCHIVING TOOLS
	// ============================================================

	{
		Tool tool;
		tool.name = "list_deleted_accounts";
		tool.description = "Scan and list all chats with deleted Telegram accounts";

		// No parameters. An `include_archive_folder` toggle used to be
		// advertised here, but toolListDeletedAccounts never reads its
		// arguments and GradualArchiver::scanDeletedAccounts() takes none --
		// the scan scope is fixed, so the toggle could not have had any
		// effect whichever way it was set.
		QJsonObject properties;

		QJsonObject schema;
		schema["type"] = "object";
		schema["properties"] = properties;
		tool.inputSchema = schema;
		_tools.append(tool);
	}

	{
		Tool tool;
		tool.name = "archive_deleted_accounts";
		tool.description = "Archive all deleted account chats to a group with date headers. Uses human simulation (random delays, active hours, rate limits) to avoid detection.";

		QJsonObject groupTitleProp;
		groupTitleProp["type"] = "string";
		groupTitleProp["description"] = "Name for the archive group (default: 'Deleted Accounts Archive')";

		QJsonObject targetGroupIdProp;
		targetGroupIdProp["type"] = "integer";
		targetGroupIdProp["description"] = "Existing group peer ID to archive into (0 = auto-create new group)";

		QJsonObject minDelayProp;
		minDelayProp["type"] = "integer";
		minDelayProp["description"] = "Minimum delay between batches in ms (default: 3000)";

		QJsonObject maxDelayProp;
		maxDelayProp["type"] = "integer";
		maxDelayProp["description"] = "Maximum delay between batches in ms (default: 15000)";

		QJsonObject dateFormatProp;
		dateFormatProp["type"] = "string";
		dateFormatProp["description"] = "Date header format, %1 = YYYY-MM-DD (default: '# %1')";

		QJsonObject addDateHeadersProp;
		addDateHeadersProp["type"] = "boolean";
		addDateHeadersProp["description"] = "Insert date headers between messages (default: true)";

		QJsonObject addChatSepProp;
		addChatSepProp["type"] = "boolean";
		addChatSepProp["description"] = "Insert separator between different chat archives (default: true)";

		QJsonObject properties;
		properties["group_title"] = groupTitleProp;
		properties["target_group_id"] = targetGroupIdProp;
		properties["min_delay_ms"] = minDelayProp;
		properties["max_delay_ms"] = maxDelayProp;
		properties["date_format"] = dateFormatProp;
		properties["add_date_headers"] = addDateHeadersProp;
		properties["add_chat_separators"] = addChatSepProp;

		QJsonObject peerIdProp;
		peerIdProp["type"] = "integer";
		peerIdProp["description"] = "Archive a single specific peer ID";
		properties["peer_id"] = peerIdProp;

		QJsonObject peerIdsProp;
		peerIdsProp["type"] = "array";
		QJsonObject peerIdItemSchema;
		peerIdItemSchema["type"] = "integer";
		peerIdsProp["items"] = peerIdItemSchema;
		peerIdsProp["description"] = "Archive specific peer IDs (array)";
		properties["peer_ids"] = peerIdsProp;

		QJsonObject schema;
		schema["type"] = "object";
		schema["properties"] = properties;
		tool.inputSchema = schema;
		_tools.append(tool);
	}

	{
		Tool tool;
		tool.name = "get_deleted_archive_status";
		tool.description = "Get current status of deleted account archiving operation";

		QJsonObject schema;
		schema["type"] = "object";
		schema["properties"] = QJsonObject();
		tool.inputSchema = schema;
		_tools.append(tool);
	}

	{
		Tool tool;
		tool.name = "pause_deleted_archive";
		tool.description = "Pause the deleted account archiving operation";

		QJsonObject schema;
		schema["type"] = "object";
		schema["properties"] = QJsonObject();
		tool.inputSchema = schema;
		_tools.append(tool);
	}

	{
		Tool tool;
		tool.name = "resume_deleted_archive";
		tool.description = "Resume a paused deleted account archiving operation";

		QJsonObject schema;
		schema["type"] = "object";
		schema["properties"] = QJsonObject();
		tool.inputSchema = schema;
		_tools.append(tool);
	}

	{
		Tool tool;
		tool.name = "cancel_deleted_archive";
		tool.description = "Cancel the deleted account archiving operation";

		QJsonObject schema;
		schema["type"] = "object";
		schema["properties"] = QJsonObject();
		tool.inputSchema = schema;
		_tools.append(tool);
	}

	{
		Tool tool;
		tool.name = "list_deleted_channels";
		tool.description = "List deleted/deactivated/forbidden channels and groups with their IDs and last 5 messages for identification";

		QJsonObject schema;
		schema["type"] = "object";
		schema["properties"] = QJsonObject();
		tool.inputSchema = schema;
		_tools.append(tool);
	}

	// Continue with remaining tools in initializer list style
	const std::vector<Tool> moreTools = {
		// ===== VOICE & TRANSLATION TOOLS =====
		Tool{
			"get_voice_transcription",
			"Get transcription of a voice message",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"message_id", QJsonObject{{"type", "integer"}, {"description", "Voice message ID to transcribe"}}},
			}}, {"required", QJsonArray{"message_id", "message_id"}}}
		},
		Tool{
			"translate_message",
			"Translate a single message to a target language",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID to translate"}}},
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat containing the message"}}},
				{"target_language", QJsonObject{{"type", "string"}, {"description", "Target language code (e.g. en, ru, es)"}}},
					{"source_language", QJsonObject{{"type", "string"}, {"description", "Language of the source text; auto detects it (default auto)."}}},
				}}, {"required", QJsonArray{"message_id", "chat_id", "target_language"}}}
		},
		Tool{
			"list_voice_personas",
			"List available TTS voice personas",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},

		// ===== BUSINESS TOOLS =====
		Tool{
			"set_away_message",
			"Set an away message for the account",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"message", QJsonObject{{"type", "string"}, {"description", "Away message text"}}},
				{"enabled", QJsonObject{{"type", "boolean"}, {"description", "Enable or disable away message"}}},
					{"end_time", QJsonObject{{"type", "string"}, {"description", "Time of day the away message stops applying, HH:MM."}}},
					{"start_time", QJsonObject{{"type", "string"}, {"description", "Time of day the away message starts applying, HH:MM."}}},
				}}, {"required", QJsonArray{"message"}}}
		},
		Tool{
			"check_business_status",
			"Check current business feature status and availability",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},

		// ===== TASK TOOLS =====
		Tool{
			"create_task_from_message",
			"Create a task from an existing message",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID to create task from"}}},
				{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat containing the message"}}},
					{"due_date", QJsonObject{{"type", "string"}, {"description", "Due date, as an ISO 8601 string."}}},
					{"priority", QJsonObject{{"type", "integer"}, {"description", "Priority; higher is more urgent (default 2)."}}},
					{"title", QJsonObject{{"type", "string"}, {"description", "Title text."}}},
				}}, {"required", QJsonArray{"message_id", "chat_id"}}}
		},

		// ===== PROFILE SETTINGS TOOLS =====
		Tool{
			"get_profile_settings",
			"Get current user profile settings (name, bio, username, phone, birthday)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"update_profile_name",
			"Update user first and/or last name",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"first_name", QJsonObject{{"type", "string"}, {"description", "New first name"}}},
				{"last_name", QJsonObject{{"type", "string"}, {"description", "New last name"}}}
			}}}
		},
		Tool{
			"update_profile_bio",
			"Update user bio/about text",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"bio", QJsonObject{{"type", "string"}, {"description", "New bio text (max 70 chars)"}}}
			}}, {"required", QJsonArray{"bio"}}}
		},
		Tool{
			"update_profile_username",
			"Update user public username",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"username", QJsonObject{{"type", "string"}, {"description", "New username"}}}
			}}, {"required", QJsonArray{"username"}}}
		},
		Tool{
			"update_profile_phone",
			"Initiate phone number change (requires SMS verification)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"phone", QJsonObject{{"type", "string"}, {"description", "New phone number"}}},
					{"code", QJsonObject{{"type", "string"}, {"description", "Confirmation code received by SMS."}}},
					{"phone_code_hash", QJsonObject{{"type", "string"}, {"description", "Hash returned by the request that sent the code."}}},
				}}, {"required", QJsonArray{"phone"}}}
		},

		// ===== PRIVACY SETTINGS TOOLS =====
		Tool{
			"get_privacy_settings",
			"Read privacy rules from Telegram: the base option plus allow/deny exceptions, for one key or all of them",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"key", QJsonObject{{"type", "string"}, {"description", "Optional; omit for all. One of: last_seen, profile_photo, phone_number, added_by_phone, forwards, calls, calls_p2p, invites, voice_messages, about, birthday, gifts_auto_save, no_paid_messages, saved_music."}}}
			}}}
		},
		Tool{
			"update_last_seen_privacy",
			"Set who can see your last seen time",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"rule", QJsonObject{{"type", "string"}, {"description", "everybody, contacts, close_friends, or nobody"}}}
			}}, {"required", QJsonArray{"rule"}}}
		},
		Tool{
			"update_profile_photo_privacy",
			"Set who can see your profile photo",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"rule", QJsonObject{{"type", "string"}, {"description", "everybody, contacts, close_friends, or nobody"}}}
			}}, {"required", QJsonArray{"rule"}}}
		},
		Tool{
			"update_phone_number_privacy",
			"Set who can see your phone number",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"rule", QJsonObject{{"type", "string"}, {"description", "everybody, contacts, close_friends, or nobody"}}}
			}}, {"required", QJsonArray{"rule"}}}
		},
		Tool{
			"update_forwards_privacy",
			"Set who can link to your account when forwarding messages",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"rule", QJsonObject{{"type", "string"}, {"description", "everybody, contacts, close_friends, or nobody"}}}
			}}, {"required", QJsonArray{"rule"}}}
		},
		Tool{
			"update_birthday_privacy",
			"Set who can see your birthday",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"rule", QJsonObject{{"type", "string"}, {"description", "everybody, contacts, close_friends, or nobody"}}}
			}}, {"required", QJsonArray{"rule"}}}
		},
		Tool{
			"update_about_privacy",
			"Set who can see your bio/about",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"rule", QJsonObject{{"type", "string"}, {"description", "everybody, contacts, close_friends, or nobody"}}}
			}}, {"required", QJsonArray{"rule"}}}
		},
		Tool{
			"get_blocked_users",
			"Get list of blocked users",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},

		// ===== SECURITY SETTINGS TOOLS =====
		Tool{
			"get_security_settings",
			"Security overview from Telegram: two-step verification state, recovery and login email set, account self-destruct, default auto-delete timer, active sessions",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"get_active_sessions",
			"Get list of all active Telegram sessions/devices",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"terminate_session",
			"Terminate a specific active session by hash",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"hash", QJsonObject{{"type", "string"}, {"description", "Session hash to terminate"}}}
			}}, {"required", QJsonArray{"hash"}}}
		},
		Tool{
			"block_user",
			"Block a user by their ID",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"user_id", QJsonObject{{"type", "integer"}, {"description", "User ID to block"}}}
			}}, {"required", QJsonArray{"user_id"}}}
		},
		Tool{
			"unblock_user",
			"Unblock a previously blocked user",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"user_id", QJsonObject{{"type", "integer"}, {"description", "User ID to unblock"}}}
			}}, {"required", QJsonArray{"user_id"}}}
		},
		Tool{
			"update_auto_delete_period",
			"Set default auto-delete period for new chats (0=off, 86400=1day, 604800=1week, 2592000=1month)",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"period", QJsonObject{{"type", "integer"}, {"description", "Auto-delete period in seconds (0, 86400, 604800, 2592000)"}}}
			}}, {"required", QJsonArray{"period"}}}
		},

		// ===== PREVIOUSLY UNREGISTERED TOOLS =====

		// --- Message Tags ---
		Tool{"add_message_tag", "Add a tag to a message", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
			{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID"}}},
			{"tag", QJsonObject{{"type", "string"}, {"description", "Tag name"}}},
					{"color", QJsonObject{{"type", "string"}, {"description", "Tag colour as a hex string (default #3390ec)."}}},
				}}, {"required", QJsonArray{"chat_id", "message_id", "tag"}}}},
		Tool{"remove_message_tag", "Remove a tag from a message", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
			{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID"}}},
			{"tag", QJsonObject{{"type", "string"}, {"description", "Tag name"}}}
		}}, {"required", QJsonArray{"chat_id", "message_id", "tag"}}}},
		Tool{"get_message_tags", "Get all tags on a message", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
			{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID"}}}
		}}, {"required", QJsonArray{"chat_id", "message_id"}}}},
		Tool{"search_by_tag", "Search messages by tag", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"tag", QJsonObject{{"type", "string"}, {"description", "Tag to search for"}}},
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Optional chat filter"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of results to return (default 50)."}}},
				}}, {"required", QJsonArray{"tag"}}}},
		Tool{"get_tag_suggestions", "Get tag suggestions for a message", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"text", QJsonObject{{"type", "string"}, {"description", "Message text to analyze"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of results to return (default 5)."}}},
				}}, {"required", QJsonArray{"text"}}}},

		// --- Translation ---
		Tool{"get_translation_history", "Get recent translations", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"limit", QJsonObject{{"type", "integer"}, {"description", "Max results"}, {"default", 50}}},
					{"target_language", QJsonObject{{"type", "string"}, {"description", "Language to translate into."}}},
				}}}},

		// --- Ad Filter ---
		Tool{"get_ad_filter_stats", "Get ad filtering statistics", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		// --- Chat Rules ---
		Tool{"get_chat_rules", "Get chat automation rules", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}}
		}}}},
		Tool{"set_chat_rules", "Set chat automation rules", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
					{"actions", QJsonObject{{"type", "object"}, {"description", "Actions the rule performs when it matches, as an object."}}},
					{"conditions", QJsonObject{{"type", "object"}, {"description", "Conditions the rule tests, as an object."}}},
					{"rule_name", QJsonObject{{"type", "string"}, {"description", "Name identifying the rule."}}},
					{"rule_type", QJsonObject{{"type", "string"}, {"description", "Kind of rule to create."}}},
				}}, {"required", QJsonArray{"chat_id"}}}},
		Tool{"test_chat_rules", "Test chat rules against sample text", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
			{"test_message", QJsonObject{{"type", "string"}, {"description", "Test message"}}}
		}}, {"required", QJsonArray{"chat_id", "test_message"}}}},

		// --- Quick Replies ---
		Tool{"update_quick_reply", "Update an existing quick reply", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"id", QJsonObject{{"type", "integer"}, {"description", "Quick reply ID"}}},
			{"text", QJsonObject{{"type", "string"}, {"description", "New reply text"}}},
					{"category", QJsonObject{{"type", "string"}, {"description", "Restrict results to one marketplace category; omit for all categories."}}},
					{"shortcut", QJsonObject{{"type", "string"}, {"description", "Quick-reply shortcut name."}}},
				}}, {"required", QJsonArray{"id", "text"}}}},
		Tool{"use_quick_reply", "Send a quick reply to a chat", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"shortcut", QJsonObject{{"type", "string"}, {"description", "Quick reply shortcut"}}},
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat to send to"}}}
		}}, {"required", QJsonArray{"shortcut", "chat_id"}}}},

		// --- Greeting/Away ---
		Tool{"set_greeting_message", "Configure greeting message", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"message", QJsonObject{{"type", "string"}, {"description", "Greeting text"}}},
			{"enabled", QJsonObject{{"type", "boolean"}, {"description", "Enable/disable"}}},
					{"delay_seconds", QJsonObject{{"type", "integer"}, {"description", "How long to wait before sending (default 0)."}}},
					{"trigger_chats", QJsonObject{{"type", "array"}, {"description", "Chat ids this applies to, as an array."}}},
				}}, {"required", QJsonArray{"message"}}}},
		Tool{"get_greeting_message", "Get current greeting configuration", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"disable_greeting", "Disable greeting message", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"test_away", "Test away message configuration", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID to test with"}}}
		}}, {"required", QJsonArray{"chat_id"}}}},
		Tool{"get_away_message", "Get current away message configuration", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"get_next_available_slot", "Get next available business hours slot", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		// --- AI Chatbot ---
		Tool{
			"configure_chatbot",
			"Configure the chatbot that auto-replies AS YOU in allowlisted chats using local oMLX; only named settings change",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"name", QJsonObject{{"type", "string"}, {"description", "Name for this chatbot."}}},
				{"personality", QJsonObject{{"type", "string"}, {"description", "Persona the replies are written in."}}},
				{"response_style", QJsonObject{{"type", "string"}, {"description", "Reply length and tone."}}},
				{"trigger_keywords", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "Reply only to messages containing one of these; empty replies to every message in allowlisted chats."}}},
				{"omlx_url", QJsonObject{{"type", "string"}, {"description", "Base URL of your local oMLX server, e.g. http://127.0.0.1:PORT. Required before it can run."}}},
				{"model", QJsonObject{{"type", "string"}, {"description", "oMLX model id; omit to let oMLX pick."}}},
				{"cooldown_seconds", QJsonObject{{"type", "integer"}, {"description", "Minimum seconds between replies in one chat (default 60)."}}},
				{"max_replies_per_hour", QJsonObject{{"type", "integer"}, {"description", "Cap on replies per hour across all chats (default 20)."}}}
			}}}
		},
		Tool{
			"test_chatbot",
			"Generate the reply the chatbot would send to a message, without sending anything",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"input", QJsonObject{{"type", "string"}, {"description", "Message to answer."}}}
			}}, {"required", QJsonArray{"input"}}}
		},
		Tool{
			"get_chatbot_analytics",
			"Replies the chatbot actually sent as you: counts, last hour, and the most recent ones",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"limit", QJsonObject{{"type", "integer"}, {"description", "Recent replies to list (default 20, max 200)."}}}
			}}}
		},

		// --- TTS/Video ---
		Tool{"text_to_speech", "Convert text to speech audio", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"text", QJsonObject{{"type", "string"}, {"description", "Text to convert"}}},
			{"voice", QJsonObject{{"type", "string"}, {"description", "Voice preset name"}}},
					{"pitch", QJsonObject{{"type", "number"}, {"description", "Voice pitch adjustment; 0 leaves it unmodified."}}},
					{"speed", QJsonObject{{"type", "number"}, {"description", "Speech rate multiplier; 1.0 is normal speed."}}},
				}}, {"required", QJsonArray{"text"}}}},
		Tool{"text_to_video", "Generate video circle from text", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"text", QJsonObject{{"type", "string"}, {"description", "Text content"}}},
					{"preset", QJsonObject{{"type", "string"}, {"description", "Named preset controlling the output style (default default)."}}},
					{"speed", QJsonObject{{"type", "number"}, {"description", "Speech rate multiplier; 1.0 is normal speed."}}},
					{"voice", QJsonObject{{"type", "string"}, {"description", "Voice to speak with."}}},
				}}, {"required", QJsonArray{"text"}}}},

		// --- Auto Reply ---
		Tool{"create_auto_reply_rule", "Create auto-reply rule", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"triggers", QJsonObject{{"type", "string"}, {"description", "Trigger keyword or pattern"}}},
			{"response", QJsonObject{{"type", "string"}, {"description", "Auto-reply text"}}},
					{"name", QJsonObject{{"type", "string"}, {"description", "Human-readable name."}}},
					{"priority", QJsonObject{{"type", "integer"}, {"description", "Priority; higher is more urgent (default 5)."}}},
				}}, {"required", QJsonArray{"triggers", "response"}}}},
		Tool{"list_auto_reply_rules", "List all auto-reply rules", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"update_auto_reply_rule", "Update an auto-reply rule", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"rule_id", QJsonObject{{"type", "integer"}, {"description", "Rule ID"}}},
			{"response", QJsonObject{{"type", "string"}, {"description", "New response text"}}},
					{"enabled", QJsonObject{{"type", "boolean"}, {"description", "Turn the feature on or off (default true)."}}},
					{"name", QJsonObject{{"type", "string"}, {"description", "Human-readable name."}}},
					{"triggers", QJsonObject{{"type", "object"}, {"description", "Trigger configuration for the rule, as an object."}}},
				}}, {"required", QJsonArray{"rule_id"}}}},
		Tool{"delete_auto_reply_rule", "Delete an auto-reply rule", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"rule_id", QJsonObject{{"type", "integer"}, {"description", "Rule ID"}}}
		}}, {"required", QJsonArray{"rule_id"}}}},
		Tool{"test_auto_reply_rule", "Test auto-reply rule against text", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"message", QJsonObject{{"type", "string"}, {"description", "Test message"}}}
		}}, {"required", QJsonArray{"message"}}}},
		Tool{"get_auto_reply_stats", "Get auto-reply usage statistics", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		// --- Gift Collections ---
		Tool{"create_gift_collection", "Create a collection around star gifts you already own. Telegram has no empty collections and no collection description or visibility flag -- a collection has a title and its gifts.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"title", QJsonObject{{"type", "string"}, {"description", "Collection title."}}},
			{"msg_ids", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", "Message IDs of the saved gifts to put in it -- at least one, since a collection cannot be created empty."}}},
				}}, {"required", QJsonArray{"title", "msg_ids"}}}},
		// share_collection used to be advertised here. Gift collections have
		// no share, publish or link method and no visibility flag; it only
		// ever set a boolean on a local row, so it was removed.
		Tool{"delete_gift_collection", "Delete one of your star gift collections. The gifts themselves are unaffected.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"collection_id", QJsonObject{{"type", "integer"}, {"description", "Collection to delete, as returned by list_gift_collections."}}}
		}}, {"required", QJsonArray{"collection_id"}}}},
		Tool{"add_to_collection", "Add one of your star gifts to a collection.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"collection_id", QJsonObject{{"type", "integer"}, {"description", "Collection to add to, as returned by list_gift_collections."}}},
			{"msg_id", QJsonObject{{"type", "integer"}, {"description", "Message ID of the saved gift in your profile -- how Telegram identifies a gift you own."}}}
		}}, {"required", QJsonArray{"collection_id", "msg_id"}}}},
		Tool{"remove_from_collection", "Remove one of your star gifts from a collection.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"collection_id", QJsonObject{{"type", "integer"}, {"description", "Collection to remove from, as returned by list_gift_collections."}}},
			{"msg_id", QJsonObject{{"type", "integer"}, {"description", "Message ID of the saved gift in your profile -- how Telegram identifies a gift you own."}}}
		}}, {"required", QJsonArray{"collection_id", "msg_id"}}}},

		// --- Auctions ---
		//
		// Telegram opens and closes star-gift auctions itself, and identifies
		// each one by the gift being auctioned -- there is no client-side
		// create, no cancel, and no separate auction id. `create_gift_auction`
		// and `cancel_auction` used to be advertised here; both were backed by
		// a local table rather than by any API, so they were removed.
		Tool{"place_bid", "Place a bid on a star-gift auction. NOT IMPLEMENTED: bidding spends stars through the payment-form flow, and nothing is recorded locally, so this always reports failure.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"gift_id", QJsonObject{{"type", "string"}, {"description", "ID of the gift being auctioned -- an auction is identified by its gift. (64-bit; pass the decimal string)"}}},
			{"bid_amount", QJsonObject{{"type", "integer"}, {"description", "Bid amount in stars."}}}
		}}, {"required", QJsonArray{"gift_id", "bid_amount"}}}},
		Tool{"list_auctions", "List the star-gift auctions Telegram currently has running, with each one's round state and this account's own position in it.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				}}}},
		Tool{"get_auction_status", "Get the live state of one star-gift auction: round progress, bid levels, gifts left, and this account's own bid if it has placed one.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"gift_id", QJsonObject{{"type", "string"}, {"description", "ID of the gift being auctioned -- an auction is identified by its gift. (64-bit; pass the decimal string)"}}}
		}}, {"required", QJsonArray{"gift_id"}}}},

		// --- Marketplace ---
		//
		// Telegram resells unique gifts by gift type, so you browse one gift's
		// listings rather than a global feed. There is no category and no
		// listing id: a copy on sale is identified by its slug, and your own
		// gift by the message id it occupies in your profile.
		Tool{"list_marketplace", "Browse the copies of one star gift currently offered for resale, each with its asking price and issue number.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"gift_id", QJsonObject{{"type", "string"}, {"description", "Gift type whose resale listings to browse. (64-bit; pass the decimal string)"}}},
			{"sort_by", QJsonObject{{"type", "string"}, {"description", "Order results by asking price (\"price\") or issue number (\"num\"); anything else leaves Telegram's default order."}, {"default", "price"}}},
			{"offset", QJsonObject{{"type", "string"}, {"description", "Opaque paging cursor from a previous call's next_offset; omit for the first page."}}},
			{"currency", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"stars", "ton"}}, {"description", "Only copies priced in this currency; omit for both."}}},
			{"fragment_only", QJsonObject{{"type", "boolean"}, {"description", "Only copies listed on Fragment (on-chain)."}, {"default", false}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of results to return (default 50)."}}},
				}}, {"required", QJsonArray{"gift_id"}}}},
		Tool{"buy_gift", "Buy a resold star gift. NOT IMPLEMENTED: this spends stars through the payment-form flow, and nothing is recorded locally, so it always reports failure.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"slug", QJsonObject{{"type", "string"}, {"description", "Slug of the specific gift copy being bought, from list_marketplace."}}}
		}}, {"required", QJsonArray{"slug"}}}},
		Tool{"delist_gift", "Take one of your star gifts off resale by clearing its asking price. Identify the gift by slug or by msg_id.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"slug", QJsonObject{{"type", "string"}, {"description", "Slug of the unique gift to take off sale. Use this or msg_id."}}},
			{"msg_id", QJsonObject{{"type", "integer"}, {"description", "Message ID of the saved gift in your profile. Use this or slug."}}}
		}}}},

		// --- Wallet/Gifts ---
		Tool{"send_gift", "Send a star gift to a user. NOT IMPLEMENTED: a gift is bought through the payment-form flow and debits real stars, so this always reports failure and records nothing", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"recipient_id", QJsonObject{{"type", "integer"}, {"description", "Recipient user ID"}}},
			{"stars_amount", QJsonObject{{"type", "integer"}, {"description", "Amount in stars"}}},
					{"anonymous", QJsonObject{{"type", "boolean"}, {"description", "Hide the sender's identity from the recipient (default false)."}}},
					{"gift_id", QJsonObject{{"type", "string"}, {"description", "Gift to send. (64-bit; pass the decimal string)"}}},
					{"message", QJsonObject{{"type", "string"}, {"description", "Message text sent with the gift."}}},
				}}, {"required", QJsonArray{"recipient_id", "stars_amount"}}}},
		Tool{"get_gift_history", "Get gift sending/receiving history", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"direction", QJsonObject{{"type", "string"}, {"description", "Filter: sent/received/both"}, {"default", "both"}}},
					{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of results to return (default 50)."}}},
				}}}},
		Tool{"list_available_gifts", "List the Telegram star gift catalog: gift_id, title, price, limited supply and resale availability", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"resale_only", QJsonObject{{"type", "boolean"}, {"description", "Only gifts with unique versions on resale (usable as list_marketplace gift_id)"}}}
		}}}},
		Tool{"get_gift_suggestions", "Get gift suggestions for a user", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"recipient_id", QJsonObject{{"type", "integer"}, {"description", "Recipient user ID"}}}
		}}, {"required", QJsonArray{"recipient_id"}}}},
		Tool{"get_gift_price_history", "Get price history for a gift type", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"gift_type", QJsonObject{{"type", "string"}, {"description", "Gift type"}}},
					{"days", QJsonObject{{"type", "integer"}, {"description", "How many days back to cover (default 30)."}}},
				}}, {"required", QJsonArray{"gift_type"}}}},

		// --- Subscriptions ---
		Tool{"subscribe_to_channel", "Subscribe to a paid channel. NOT IMPLEMENTED: a star subscription goes through the payment form behind the channel's invite link and recurs, so this always reports failure and records nothing.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"channel_id", QJsonObject{{"type", "integer"}, {"description", "Channel ID"}}},
					{"tier", QJsonObject{{"type", "string"}, {"description", "Subscription tier (default basic)."}}},
				}}, {"required", QJsonArray{"channel_id"}}}},
		Tool{"unsubscribe_from_channel", "Unsubscribe from a channel", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"channel_id", QJsonObject{{"type", "integer"}, {"description", "Channel ID"}}},
					{"subscription_id", QJsonObject{{"type", "string"}, {"description", "Subscription to act on."}}},
				}}, {"required", QJsonArray{"channel_id"}}}},
		Tool{"get_subscription_stats", "Get subscription spending statistics", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		// --- Monetization ---
		Tool{"get_earnings", "Get creator earnings data", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
					{"channel_id", QJsonObject{{"type", "integer"}, {"description", "Channel this applies to."}}},
				}}}},
		Tool{"withdraw_earnings", "Withdraw earnings. With to_wallet: true it sends TON or Stars revenue to this account's TON wallet, using the temporary 2FA password the app caches for about 10 minutes after the 2FA password is entered there; without one it refuses. Previews unless confirm: true. The Fragment withdrawal (to_wallet false) is NOT IMPLEMENTED: its URL needs an SRP proof of the 2FA password, which this server does not hold.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"amount", QJsonObject{{"type", "number"}, {"description", "Amount to withdraw; with to_wallet, omit or 0 for the whole balance"}}},
			{"method", QJsonObject{{"type", "string"}, {"description", "Which revenue: ton or stars"}, {"default", "ton"}}},
			{"to_wallet", QJsonObject{{"type", "boolean"}, {"description", "Withdraw to this account's TON wallet"}, {"default", false}}},
			{"confirm", QJsonObject{{"type", "boolean"}, {"description", "Actually withdraw; otherwise only previews"}, {"default", false}}},
					{"channel_id", QJsonObject{{"type", "integer"}, {"description", "Channel this applies to."}}},
				}}}},
		Tool{"set_monetization_rules", "Configure monetization rules", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"rules", QJsonObject{{"type", "object"}, {"description", "Monetization rules configuration"}}}
		}}, {"required", QJsonArray{"rules"}}}},
		Tool{"get_monetization_analytics", "Get monetization analytics", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
				}}}},

		// --- Budget ---
		Tool{"set_spending_budget", "Set spending budget limits", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"daily_limit", QJsonObject{{"type", "number"}, {"description", "Daily spending limit"}}},
			{"monthly_limit", QJsonObject{{"type", "number"}, {"description", "Monthly spending limit"}}},
					{"weekly_limit", QJsonObject{{"type", "number"}, {"description", "Weekly spending cap; 0 means no limit (default 0)."}}},
				}}}},
		Tool{"set_budget_alert", "Set budget alert threshold", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"threshold", QJsonObject{{"type", "number"}, {"description", "Alert threshold amount"}}},
					{"type", QJsonObject{{"type", "string"}, {"description", "How threshold is read: percentage or absolute (default percentage)."}}},
				}}, {"required", QJsonArray{"threshold"}}}},

		// --- Stars ---
		// request_stars used to be advertised here. Telegram has no such
		// feature -- the tool's own note said so -- and its body composed a
		// message, deliberately declined to send it, wrote a local row and
		// answered success, so the person being asked was never contacted.
		// Ask with send_message.
		Tool{"get_stars_leaderboard", "Get stars leaderboard", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
		}}}},
		Tool{"get_stars_history", "Get stars transaction history", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"limit", QJsonObject{{"type", "integer"}, {"description", "Max entries"}, {"default", 50}}},
					{"direction", QJsonObject{{"type", "string"}, {"description", "Which transactions to include: all, inbound, or outbound (default all)."}}},
				}}}},
		Tool{"get_stars_rate", "Get current stars exchange rate", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"convert_stars", "Convert stars to/from other currencies", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"stars_amount", QJsonObject{{"type", "integer"}, {"description", "Amount to convert"}}},
					{"target", QJsonObject{{"type", "string"}, {"description", "Currency to convert into (default usd)."}}},
				}}, {"required", QJsonArray{"stars_amount"}}}},
		Tool{"categorize_transaction", "Categorize a transaction", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"transaction_id", QJsonObject{{"type", "integer"}, {"description", "Transaction ID"}}},
			{"category", QJsonObject{{"type", "string"}, {"description", "Category name"}}}
		}}, {"required", QJsonArray{"transaction_id", "category"}}}},
		Tool{"send_star_reaction", "Send a star reaction to a message", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
			{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID"}}},
			{"stars_count", QJsonObject{{"type", "integer"}, {"description", "Stars count"}}}
		}}, {"required", QJsonArray{"chat_id", "message_id", "stars_count"}}}},
		Tool{"get_star_reactions", "Get star reactions for messages", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID"}}},
					{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message this applies to."}}},
				}}}},
		Tool{"get_reaction_analytics", "Get reaction analytics", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
					{"period", QJsonObject{{"type", "string"}, {"description", "Time window to report over, such as day, week or month (default week)."}}},
				}}}},
		Tool{"get_top_reacted", "Get most reacted messages", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"limit", QJsonObject{{"type", "integer"}, {"description", "Max entries"}, {"default", 10}}}
		}}}},
		Tool{"set_reaction_price", "Set custom star reaction price", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"min_stars", QJsonObject{{"type", "integer"}, {"description", "Price in stars"}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
				}}, {"required", QJsonArray{"min_stars"}}}},

		// --- Portfolio ---
		Tool{"get_portfolio", "Get gift portfolio holdings", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"get_portfolio_value", "Get total portfolio value", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"get_portfolio_history", "Get portfolio value history", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"days", QJsonObject{{"type", "integer"}, {"description", "Number of days"}, {"default", 30}}}
		}}}},
		Tool{"set_price_alert", "Set price alert for a gift type", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"gift_type", QJsonObject{{"type", "string"}, {"description", "Gift type"}}},
			{"target_price", QJsonObject{{"type", "number"}, {"description", "Target price"}}},
			{"direction", QJsonObject{{"type", "string"}, {"description", "above or below"}, {"default", "above"}}}
		}}, {"required", QJsonArray{"gift_type", "target_price"}}}},
		Tool{"get_price_predictions", "Get price predictions for a gift type", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"gift_type", QJsonObject{{"type", "string"}, {"description", "Gift type to predict"}}}
		}}, {"required", QJsonArray{"gift_type"}}}},

		// --- Achievements ---
		Tool{"list_achievements", "List all available achievements", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"get_achievement_progress", "Get progress on an achievement", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"achievement_id", QJsonObject{{"type", "string"}, {"description", "Achievement ID"}}}
		}}, {"required", QJsonArray{"achievement_id"}}}},
		Tool{"claim_achievement_reward", "Claim reward for completed achievement", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"achievement_id", QJsonObject{{"type", "string"}, {"description", "Achievement ID"}}}
		}}, {"required", QJsonArray{"achievement_id"}}}},
		Tool{"share_achievement", "Share an achievement to a chat", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"achievement_id", QJsonObject{{"type", "string"}, {"description", "Achievement ID"}}},
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat to share to"}}}
		}}, {"required", QJsonArray{"achievement_id"}}}},
		Tool{"get_achievement_suggestions", "Get suggested achievements close to completion", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"get_leaderboard", "Get leaderboard by stars, gifts, or portfolio", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"type", QJsonObject{{"type", "string"}, {"description", "Leaderboard type (stars/gifts/portfolio)"}, {"default", "stars"}}},
			{"limit", QJsonObject{{"type", "integer"}, {"description", "Max entries"}, {"default", 10}}}
		}}}},

		// --- Paid Content ---
		Tool{"create_paid_post", "Create paid content post", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"content", QJsonObject{{"type", "string"}, {"description", "Content text"}}},
			{"price", QJsonObject{{"type", "integer"}, {"description", "Price in stars"}}},
					{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat this applies to."}}},
					{"preview", QJsonObject{{"type", "string"}, {"description", "Public preview text shown before purchase."}}},
				}}, {"required", QJsonArray{"content", "price"}}}},
		Tool{"set_content_price", "Set price for content", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"content_id", QJsonObject{{"type", "integer"}, {"description", "Content ID"}}},
			{"price", QJsonObject{{"type", "integer"}, {"description", "New price in stars"}}}
		}}, {"required", QJsonArray{"content_id", "price"}}}},
		Tool{"get_paid_content_stats", "Get paid content statistics", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"unlock_content", "Unlock paid content", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"content_id", QJsonObject{{"type", "integer"}, {"description", "Content ID to unlock"}}}
		}}, {"required", QJsonArray{"content_id"}}}},
		Tool{"list_purchased_content", "List purchased content", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"refund_content", "Refund a star charge someone paid you. A charge is identified by the charge_id issued with the payment; there is no content id in this flow.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"user_id", QJsonObject{{"type", "integer"}, {"description", "User who made the payment being refunded."}}},
			{"charge_id", QJsonObject{{"type", "string"}, {"description", "Charge ID issued with the payment."}}},
				}}, {"required", QJsonArray{"user_id", "charge_id"}}}},

		// --- Creator ---
		Tool{"create_exclusive_content", "Create exclusive content for subscribers", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"content", QJsonObject{{"type", "string"}, {"description", "Content text"}}},
			{"tier", QJsonObject{{"type", "string"}, {"description", "Subscriber tier"}, {"default", "all"}}},
					{"price", QJsonObject{{"type", "integer"}, {"description", "Price in Telegram Stars (default 0)."}}},
				}}, {"required", QJsonArray{"content"}}}},
		Tool{"get_subscriber_analytics", "Get subscriber analytics", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"send_subscriber_message", "Send message to subscribers", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"message", QJsonObject{{"type", "string"}, {"description", "Message text"}}},
			{"tier", QJsonObject{{"type", "string"}, {"description", "Target tier"}, {"default", "all"}}},
					{"channel_id", QJsonObject{{"type", "integer"}, {"description", "Channel this applies to."}}},
				}}, {"required", QJsonArray{"message"}}}},
		Tool{"set_subscriber_tiers", "Configure subscriber tiers", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"tiers", QJsonObject{{"type", "array"}, {"description", "Tier configurations"}}}
		}}, {"required", QJsonArray{"tiers"}}}},
		Tool{"get_creator_dashboard", "Get creator dashboard overview", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		// --- Mini Apps ---
		Tool{
			"list_miniapp_permissions",
			"Mini apps installed in your attachment and side menus, with write-access, emoji-status permission and any local budget",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}
		},
		Tool{
			"approve_miniapp_spend",
			"Pay a mini app's Stars invoice. Without confirm it only shows the amount; with confirm it pays real Stars, within any local budget",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"miniapp_id", QJsonObject{{"type", "integer"}, {"description", "Bot user id that issued the invoice."}}},
				{"invoice", QJsonObject{{"type", "string"}, {"description", "Invoice slug or the t.me/$slug link the mini app opened."}}},
				{"confirm", QJsonObject{{"type", "boolean"}, {"description", "true to actually pay; default only previews."}}}
			}}, {"required", QJsonArray{"miniapp_id", "invoice"}}}
		},
		Tool{
			"revoke_miniapp_permission",
			"Remove a mini app from your menus, or take back its permission to change your emoji status",
			QJsonObject{{"type", "object"}, {"properties", QJsonObject{
				{"miniapp_id", QJsonObject{{"type", "integer"}, {"description", "Bot user id."}}},
				{"permission", QJsonObject{{"type", "string"}, {"description", "attach_menu (default) or emoji_status."}}}
			}}, {"required", QJsonArray{"miniapp_id"}}}
		},

		// --- Semantic Search ---
		Tool{"semantic_index_messages", "Index messages for semantic search (alias for index_messages)", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID to index"}}},
			{"limit", QJsonObject{{"type", "integer"}, {"description", "Max messages to index"}, {"default", 1000}}},
					{"rebuild", QJsonObject{{"type", "boolean"}, {"description", "Rebuild the index from scratch instead of updating it (default false)."}}},
				}}, {"required", QJsonArray{"chat_id"}}}},

		// --- Tasks ---
		Tool{"update_task", "Update a task's status or details", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"task_id", QJsonObject{{"type", "integer"}, {"description", "Task ID"}}},
			{"status", QJsonObject{{"type", "string"}, {"description", "New status (pending/in_progress/completed)"}}},
					{"priority", QJsonObject{{"type", "integer"}, {"description", "Priority; higher is more urgent (default -1)."}}},
					{"title", QJsonObject{{"type", "string"}, {"description", "Title text."}}},
				}}, {"required", QJsonArray{"task_id"}}}},

		// ===== V6.5.1 FEATURE TOOLS (10) =====

		Tool{"request_message_summary", "Request an AI-generated summary of a message using Telegram's server-side AI", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat ID containing the message"}}},
			{"message_id", QJsonObject{{"type", "integer"}, {"description", "Message ID to summarize"}}},
			{"language", QJsonObject{{"type", "string"}, {"description", "Language code for the summary (e.g. 'en', 'ru', 'es')"}, {"default", "en"}}}
		}}, {"required", QJsonArray{"chat_id", "message_id"}}}},

		Tool{"list_folders", "List all chat folders/filters with their settings and included chat counts", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		Tool{"create_folder", "Create a new chat folder with inclusion/exclusion rules", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"title", QJsonObject{{"type", "string"}, {"description", "Folder title"}}},
			{"icon_emoji", QJsonObject{{"type", "string"}, {"description", "Folder icon emoji"}}},
			{"include_contacts", QJsonObject{{"type", "boolean"}, {"description", "Include contact chats"}, {"default", false}}},
			{"include_non_contacts", QJsonObject{{"type", "boolean"}, {"description", "Include non-contact chats"}, {"default", false}}},
			{"include_groups", QJsonObject{{"type", "boolean"}, {"description", "Include group chats"}, {"default", false}}},
			{"include_channels", QJsonObject{{"type", "boolean"}, {"description", "Include channels"}, {"default", false}}},
			{"include_bots", QJsonObject{{"type", "boolean"}, {"description", "Include bot chats"}, {"default", false}}},
			{"exclude_muted", QJsonObject{{"type", "boolean"}, {"description", "Exclude muted chats"}, {"default", false}}},
			{"exclude_read", QJsonObject{{"type", "boolean"}, {"description", "Exclude read chats"}, {"default", false}}},
			{"exclude_archived", QJsonObject{{"type", "boolean"}, {"description", "Exclude archived chats"}, {"default", false}}},
			{"include_chat_ids", QJsonObject{{"type", "array"}, {"description", "Specific chat IDs to always include"}, {"items", QJsonObject{{"type", "integer"}}}}},
			{"exclude_chat_ids", QJsonObject{{"type", "array"}, {"description", "Specific chat IDs to always exclude"}, {"items", QJsonObject{{"type", "integer"}}}}}
		}}, {"required", QJsonArray{"title"}}}},

		Tool{"update_folder", "Update an existing chat folder's settings", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"folder_id", QJsonObject{{"type", "integer"}, {"description", "Folder ID to update"}}},
			{"title", QJsonObject{{"type", "string"}, {"description", "New folder title"}}},
			{"icon_emoji", QJsonObject{{"type", "string"}, {"description", "New folder icon emoji"}}},
			{"include_contacts", QJsonObject{{"type", "boolean"}, {"description", "Include contact chats"}}},
			{"include_non_contacts", QJsonObject{{"type", "boolean"}, {"description", "Include non-contact chats"}}},
			{"include_groups", QJsonObject{{"type", "boolean"}, {"description", "Include group chats"}}},
			{"include_channels", QJsonObject{{"type", "boolean"}, {"description", "Include channels"}}},
			{"include_bots", QJsonObject{{"type", "boolean"}, {"description", "Include bot chats"}}},
			{"exclude_muted", QJsonObject{{"type", "boolean"}, {"description", "Exclude muted chats"}}},
			{"exclude_read", QJsonObject{{"type", "boolean"}, {"description", "Exclude read chats"}}},
			{"exclude_archived", QJsonObject{{"type", "boolean"}, {"description", "Exclude archived chats"}}},
		}}, {"required", QJsonArray{"folder_id"}}}},

		Tool{"delete_folder", "Delete a chat folder (does not delete the chats inside it)", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"folder_id", QJsonObject{{"type", "integer"}, {"description", "Folder ID to delete"}}}
		}}, {"required", QJsonArray{"folder_id"}}}},

		Tool{"reorder_folders", "Reorder chat folders by specifying the new order of folder IDs", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"folder_ids", QJsonObject{{"type", "array"}, {"description", "Array of folder IDs in desired display order"}, {"items", QJsonObject{{"type", "integer"}}}}}
		}}, {"required", QJsonArray{"folder_ids"}}}},

		Tool{"transfer_group_ownership", "Transfer ownership of a group or channel to another user (requires 2FA)", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Group or channel ID"}}},
			{"new_owner_id", QJsonObject{{"type", "integer"}, {"description", "User ID of the new owner"}}}
		}}, {"required", QJsonArray{"chat_id", "new_owner_id"}}}},

		Tool{"craft_star_gift", "Craft a unique gift by combining multiple saved star gifts", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"gift_ids", QJsonObject{{"type", "array"}, {"description", "Array of saved gift identifiers to combine"}, {"items", QJsonObject{{"type", "string"}}}}}
		}}, {"required", QJsonArray{"gift_ids"}}}},

		Tool{"get_craft_options", "Get available crafting options and recipes for star gifts", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		Tool{"export_topic", "Export messages from a forum topic to JSON or text format", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Forum supergroup chat ID"}}},
			{"topic_id", QJsonObject{{"type", "integer"}, {"description", "Forum topic ID (message ID of the topic creation message)"}}},
			{"limit", QJsonObject{{"type", "integer"}, {"description", "Maximum number of messages to export"}, {"default", 100}}},
			{"format", QJsonObject{{"type", "string"}, {"description", "Export format: 'json' or 'text'"}, {"default", "json"}, {"enum", QJsonArray{"json", "text"}}}}
		}}, {"required", QJsonArray{"chat_id", "topic_id"}}}},
	};
	for (const auto &t : moreTools) {
		_tools.append(t);
	}

	// These were callable but never advertised, so no client could discover
	// them and tools/list understated the surface by eight. Schemas below are
	// taken from what each implementation actually reads, not from what its
	// name suggests.
	const QVector<Tool> unlistedTools = {
		Tool{"create_channel", "Create a channel or supergroup and return its chat_id", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"title", QJsonObject{{"type", "string"}, {"description", "Channel title"}}},
			{"about", QJsonObject{{"type", "string"}, {"description", "Channel description"}}},
			{"megagroup", QJsonObject{{"type", "boolean"}, {"description", "Create a supergroup instead of a broadcast channel"}, {"default", false}}}
		}}, {"required", QJsonArray{"title"}}}},

		Tool{"delete_channel", "Delete a channel or supergroup (creator only)", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel to delete"}}}
		}}, {"required", QJsonArray{"chat_id"}}}},

		Tool{"set_channel_username", "Set or clear a channel's public username (pass an empty string to clear)", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel to update"}}},
			{"username", QJsonObject{{"type", "string"}, {"description", "Public username, without the @"}}}
		}}, {"required", QJsonArray{"chat_id", "username"}}}},

		Tool{"check_channel_username", "Check whether a public username is available for a channel", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel that would take the username"}}},
			{"username", QJsonObject{{"type", "string"}, {"description", "Username to test, without the @"}}}
		}}, {"required", QJsonArray{"chat_id", "username"}}}},

		// COMMUNITY TOOLS -- a community is a channel that groups other chats
		// under one dialogs row. `chat_id` always names the community itself;
		// `member_chat_id` names a chat inside it.
		Tool{"list_communities", "List the communities this account has joined", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		Tool{"get_community", "Get a community's details and the chats linked into it", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The community channel"}}}
		}}, {"required", QJsonArray{"chat_id"}}}},

		Tool{"create_community", "Create a community around a first chat and return its chat_id", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"title", QJsonObject{{"type", "string"}, {"description", "Community title"}}},
			{"first_chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat to link in at creation; Telegram requires one"}}},
			{"about", QJsonObject{{"type", "string"}, {"description", "Community description"}}},
			{"hidden", QJsonObject{{"type", "boolean"}, {"description", "Create it hidden rather than publicly listed"}, {"default", false}}}
		}}, {"required", QJsonArray{"title", "first_chat_id"}}}},

		Tool{"add_chat_to_community", "Link a chat into a community. Returns pending_approval when the community's admins have to approve the link", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The community channel"}}},
			{"member_chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat to link in"}}},
			{"visible", QJsonObject{{"type", "boolean"}, {"description", "Show the chat to everyone rather than only to members"}, {"default", true}}}
		}}, {"required", QJsonArray{"chat_id", "member_chat_id"}}}},

		Tool{"remove_chat_from_community", "Unlink a chat from a community", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The community channel"}}},
			{"member_chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat to unlink"}}}
		}}, {"required", QJsonArray{"chat_id", "member_chat_id"}}}},

		Tool{"set_community_collapsed", "Collapse or expand a community's row in the chats list", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The community channel"}}},
			{"collapsed", QJsonObject{{"type", "boolean"}, {"description", "True to collapse the group of chats into one row"}}}
		}}, {"required", QJsonArray{"chat_id", "collapsed"}}}},

		Tool{"list_community_join_requests", "List chats waiting for approval to join a community", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The community channel"}}},
			{"limit", QJsonObject{{"type", "integer"}, {"description", "How many requests to return"}, {"default", 50}}},
			{"offset", QJsonObject{{"type", "string"}, {"description", "next_offset from a previous call, to page through"}}}
		}}, {"required", QJsonArray{"chat_id"}}}},

		Tool{"review_community_join_request", "Approve or reject a pending community join request, or every pending one at once", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The community channel"}}},
			{"approve", QJsonObject{{"type", "boolean"}, {"description", "True to approve, false to reject"}}},
			{"member_chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat whose request to decide; ignored when all is true"}}},
			{"all", QJsonObject{{"type", "boolean"}, {"description", "Decide every pending request at once"}, {"default", false}}}
		}}, {"required", QJsonArray{"chat_id", "approve"}}}},

		// DOWNLOAD TOOLS
		Tool{"list_downloads", "List what this account is downloading and what it has downloaded", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		Tool{"clear_finished_downloads", "Remove finished downloads from the downloads list, leaving the files on disk", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		Tool{"delete_downloaded_files", "Delete downloaded files from disk and clear the downloads list", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		Tool{"get_auto_download_settings", "Read the auto-download limits for private chats, groups and channels", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},

		Tool{"set_auto_download_settings", "Turn auto-download on or off for a source, either wholesale or for one media type", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"source", QJsonObject{{"type", "string"}, {"description", "private_chats, groups or channels"}}},
			{"enabled", QJsonObject{{"type", "boolean"}, {"description", "True to enable, false to disable"}}},
			{"type", QJsonObject{{"type", "string"}, {"description", "photo, video, voice_message, video_message, music, gif or file. Omit to set the whole source at once"}}},
			{"bytes_limit", QJsonObject{{"type", "integer"}, {"description", "Largest file to fetch automatically, in bytes. Only with type; defaults to no limit"}}}
		}}, {"required", QJsonArray{"source", "enabled"}}}},

		// RICH MESSAGE TOOLS
		Tool{"list_rich_messages", "Find messages in a chat that carry a rich page rather than plain text", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat to scan"}}},
			{"limit", QJsonObject{{"type", "integer"}, {"description", "How many to return"}, {"default", 50}}}
		}}, {"required", QJsonArray{"chat_id"}}}},

		Tool{"save_rich_message_html", "Write a rich message out as a self-contained HTML folder. Starts the work and returns; media is fetched in the background", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Chat holding the message"}}},
			{"message_id", QJsonObject{{"type", "integer"}, {"description", "The rich message"}}},
			{"path", QJsonObject{{"type", "string"}, {"description", "Directory to write into; defaults to the export directory"}}}
		}}, {"required", QJsonArray{"chat_id", "message_id"}}}},

		// TLGRM 7.5.1 TOOLS: News, staking, bot widgets, resale search, dictation
		Tool{"get_news_feed", "Read the News feed: posts from the channels added to News, newest first. Each message carries chat_id, message_id and date; pass next_offset back to page older posts.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"limit", QJsonObject{{"type", "integer"}, {"description", "How many posts (default 20, at most 100)"}}},
			{"offset", QJsonObject{{"type", "object"}, {"description", "next_offset from a previous call"}, {"properties", QJsonObject{{"date", QJsonObject{{"type", "integer"}}}, {"chat_id", QJsonObject{{"type", "integer"}}}, {"message_id", QJsonObject{{"type", "integer"}}}}}}}
		}}}},
		Tool{"get_for_you_feed", "Read the For You feed of recommended channel posts, optionally searched by a query.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"query", QJsonObject{{"type", "string"}, {"description", "Search the recommendations"}}},
			{"refresh", QJsonObject{{"type", "boolean"}, {"description", "Ask for a fresh set of recommendations"}}},
			{"limit", QJsonObject{{"type", "integer"}, {"description", "How many items (default 20, at most 100)"}}}
		}}}},
		Tool{"mark_feed_read", "Mark the News feed read up to a post.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"max_position", QJsonObject{{"type", "object"}, {"description", "date, chat_id and message_id of the newest post to mark read, as get_news_feed returns them"}, {"properties", QJsonObject{{"date", QJsonObject{{"type", "integer"}}}, {"chat_id", QJsonObject{{"type", "integer"}}}, {"message_id", QJsonObject{{"type", "integer"}}}}}}}
		}}, {"required", QJsonArray{"max_position"}}}},
		Tool{"list_feed_interests", "List the News interest categories and which are selected.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"set_feed_interests", "Replace the selected News interest categories.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"category_ids", QJsonObject{{"type", "array"}, {"description", "Category ids from list_feed_interests; an empty array clears the selection"}, {"items", QJsonObject{{"type", "integer"}}}}}
		}}, {"required", QJsonArray{"category_ids"}}}},
		Tool{"rate_feed_post", "Like or dislike a channel post in the feed, which steers the For You recommendations.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The channel"}}},
			{"message_id", QJsonObject{{"type", "integer"}, {"description", "The post"}}},
			{"rating", QJsonObject{{"type", "string"}, {"description", "like or dislike"}, {"enum", QJsonArray{"like", "dislike"}}}}
		}}, {"required", QJsonArray{"chat_id", "message_id", "rating"}}}},
		Tool{"set_channel_in_news", "Add a channel you follow to News or remove it.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"channel_id", QJsonObject{{"type", "integer"}, {"description", "A broadcast channel"}}},
			{"in_news", QJsonObject{{"type", "boolean"}, {"description", "true adds it to News, false removes it"}}}
		}}, {"required", QJsonArray{"channel_id", "in_news"}}}},
		Tool{"join_channel", "Join a channel or supergroup this client knows. for_news joins a channel to read it in News.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"channel_id", QJsonObject{{"type", "integer"}, {"description", "The channel or supergroup"}}},
			{"for_news", QJsonObject{{"type", "boolean"}, {"description", "Join for News"}}}
		}}, {"required", QJsonArray{"channel_id"}}}},
		Tool{"get_staking_info", "Read TON staking: APR, staked, available and pending nanotons, when the round closes, and whether deposits are open. Staking itself is signed by the wallet in the app; this tool only reads.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"get_bot_profile_widget", "Read a bot's profile widget: its query flags, payload size and its public and chat data. The widget's HTML is bot code and is never returned or run.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"bot_id", QJsonObject{{"type", "integer"}, {"description", "The bot"}}},
			{"refresh", QJsonObject{{"type", "boolean"}, {"description", "Fetch the public data from Telegram again"}}}
		}}, {"required", QJsonArray{"bot_id"}}}},
		Tool{"set_bot_settings", "Change settings of a bot you own: inline mode, group access, business, forum and bot-to-bot options. Only the fields passed change.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"bot_id", QJsonObject{{"type", "integer"}, {"description", "A bot you own"}}},
			{"inline_mode", QJsonObject{{"type", "boolean"}, {"description", "Inline mode"}}},
			{"inline_placeholder", QJsonObject{{"type", "string"}, {"description", "Inline query placeholder"}}},
			{"inline_geo", QJsonObject{{"type", "boolean"}, {"description", "Ask for location in inline mode"}}},
			{"inline_feedback", QJsonObject{{"type", "integer"}, {"description", "Inline feedback percent"}}},
			{"no_chats", QJsonObject{{"type", "boolean"}, {"description", "Disallow adding the bot to groups"}}},
			{"chat_history", QJsonObject{{"type", "boolean"}, {"description", "Let the bot read group history"}}},
			{"business", QJsonObject{{"type", "boolean"}, {"description", "Business mode"}}},
			{"can_manage_bots", QJsonObject{{"type", "boolean"}, {"description", "Let the bot manage other bots"}}},
			{"guest_chat", QJsonObject{{"type", "boolean"}, {"description", "Guest chat"}}},
			{"guard", QJsonObject{{"type", "boolean"}, {"description", "Guard mode"}}},
			{"forum_view", QJsonObject{{"type", "boolean"}, {"description", "Forum view in the bot chat"}}},
			{"forum_can_manage_topics", QJsonObject{{"type", "boolean"}, {"description", "Users can manage topics"}}},
			{"forum_sidebar", QJsonObject{{"type", "boolean"}, {"description", "Forum sidebar"}}},
			{"bot_to_bot_communication", QJsonObject{{"type", "boolean"}, {"description", "Bot-to-bot communication"}}},
			{"callback_mode", QJsonObject{{"type", "string"}, {"description", "Callback mode"}}}
		}}, {"required", QJsonArray{"bot_id"}}}},
		Tool{"search_resale_gifts", "Search resale listings across several gift types at once, by text, currency and sort order.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"gift_ids", QJsonObject{{"type", "array"}, {"description", "Gift type ids from list_star_gifts (64-bit; pass decimal strings)"}, {"items", QJsonObject{{"type", "string"}}}}},
			{"query", QJsonObject{{"type", "string"}, {"description", "Search text"}}},
			{"currency", QJsonObject{{"type", "string"}, {"description", "stars or ton to see one currency only"}, {"enum", QJsonArray{"stars", "ton"}}}},
			{"sort", QJsonObject{{"type", "string"}, {"description", "date (default), price or number"}, {"enum", QJsonArray{"date", "price", "number"}}}},
			{"descending", QJsonObject{{"type", "boolean"}, {"description", "Reverse the sort"}}},
			{"offset", QJsonObject{{"type", "string"}, {"description", "next_offset from a previous call"}}},
			{"limit", QJsonObject{{"type", "integer"}, {"description", "How many listings (default 50, at most 100)"}}}
		}}, {"required", QJsonArray{"gift_ids"}}}},
		Tool{"report_not_spam", "Tell Telegram a chat it marked as spam is not spam; get_chat_info shows the mark as spam_marked.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The chat"}}}
		}}, {"required", QJsonArray{"chat_id"}}}},
		Tool{"transcribe_voice_local", "Transcribe a loaded voice message, audio file or round video on this computer with Telegram's own local speech models (Settings > Dictation), without sending it anywhere. Distinct from the Whisper tools and from transcribe_voice_message, which uses Telegram's server.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The chat"}}},
			{"message_id", QJsonObject{{"type", "integer"}, {"description", "The message"}}}
		}}, {"required", QJsonArray{"chat_id", "message_id"}}}},
		Tool{"list_accounts", "List the accounts signed in to this Tlgrm: index, user id, username, name, masked phone, which one the window shows (active) and which one MCP answers for (mcp_bound). Every tool reply carries the bound account as \"account\". Read-only.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{}}}},
		Tool{"switch_account", "Switch Tlgrm to another signed-in account and bind MCP to it, waiting until it is ready. This changes the account shown in the window. Changes no Telegram data. Returns the account now active and its chat count. MCP also follows switches made in the window.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"account", QJsonObject{{"type", "string"}, {"description", "The index from list_accounts, the user id, or @username"}}}
		}}, {"required", QJsonArray{"account"}}}},

		// TLGRM 7.4.7 TOOLS: stories, on-chain gifts, layer 234
		Tool{"list_onchain_gifts", "List this account's unique star gifts with their on-chain state: whether each is on the TON blockchain (gift_address, owner_address), on sale on-chain, its fixed or offer sale terms and when it can be withdrawn. Read-only.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"offset", QJsonObject{{"type", "string"}, {"description", "Paging cursor from a previous next_offset"}}},
			{"limit", QJsonObject{{"type", "integer"}, {"description", "How many gifts to return (max 100)"}, {"default", 50}}}
		}}}},
		Tool{"decline_onchain_gift_offer", "Decline a buyer's on-chain offer for one of your gifts; the buyer's escrowed TON is refunded. Server-side only, no wallet signature. Previews unless confirm: true. Accepting, buying, listing or cancelling on-chain needs the wallet to sign and is only possible in the app.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"offer_msg_id", QJsonObject{{"type", "integer"}, {"description", "Id of the offer service message in the chat with the buyer"}}},
			{"confirm", QJsonObject{{"type", "boolean"}, {"description", "Actually decline; otherwise only previews"}, {"default", false}}}
		}}, {"required", QJsonArray{"offer_msg_id"}}}},
		Tool{"withdraw_gift_onchain", "Move one of your unique gifts onto the TON blockchain. Uses the temporary 2FA password the app caches for about 10 minutes after the 2FA password is entered there; without one it refuses. Previews unless confirm: true.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"slug", QJsonObject{{"type", "string"}, {"description", "Slug of the unique gift. Use this or msg_id."}}},
			{"msg_id", QJsonObject{{"type", "integer"}, {"description", "Message id of the saved gift. Use this or slug."}}},
			{"keep_on_profile", QJsonObject{{"type", "boolean"}, {"description", "Keep showing the gift on your profile"}, {"default", true}}},
			{"confirm", QJsonObject{{"type", "boolean"}, {"description", "Actually withdraw; otherwise only previews"}, {"default", false}}}
		}}}},
		Tool{"list_transcription_models", "List the on-device speech transcription models Telegram offers: each model's file, size, languages and version.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"version", QJsonObject{{"type", "integer"}, {"description", "Model version this client already has; 0 for all"}, {"default", 0}}}
		}}}},
		Tool{"invite_users_to_bot", "Invite users to start a bot (messages.inviteUsersToBot).", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"bot_id", QJsonObject{{"type", "integer"}, {"description", "User id of the bot"}}},
			{"user_ids", QJsonObject{{"type", "array"}, {"description", "User ids to invite"}, {"items", QJsonObject{{"type", "integer"}}}}}
		}}, {"required", QJsonArray{"bot_id", "user_ids"}}}},
		Tool{"set_chat_ai_style", "Set or clear the AI compose style Telegram applies to drafts in one chat: tone (a preset name or a custom prompt), target language, emoji and proofreading. With no style fields it clears the style.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The chat"}}},
			{"tone", QJsonObject{{"type", "string"}, {"description", "Preset tone name"}}},
			{"custom_prompt", QJsonObject{{"type", "string"}, {"description", "Free-text tone instruction, used instead of tone"}}},
			{"to_lang", QJsonObject{{"type", "string"}, {"description", "Language code to translate into"}}},
			{"emojify", QJsonObject{{"type", "boolean"}, {"description", "Add emoji"}, {"default", false}}},
			{"proofread", QJsonObject{{"type", "boolean"}, {"description", "Fix spelling and grammar"}, {"default", false}}}
		}}, {"required", QJsonArray{"chat_id"}}}},
		Tool{"get_message_widget", "Read the metadata of a sandboxed HTML widget attached to a loaded message: size, widget id, query flags and its public and chat data. The widget's HTML is bot code and is never returned or run.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The chat"}}},
			{"message_id", QJsonObject{{"type", "integer"}, {"description", "The message with the widget"}}}
		}}, {"required", QJsonArray{"chat_id", "message_id"}}}},
		Tool{"mark_transaction_spam", "Mark or unmark a TON wallet transaction as spam in this client's database. Telegram has no API to report a wallet transaction, so the mark is local; create_crypto_payment action=get_history shows it as marked_spam_locally next to the server's suspected_spam.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"transaction_id", QJsonObject{{"type", "string"}, {"description", "Transaction id from create_crypto_payment action=get_history"}}},
			{"spam", QJsonObject{{"type", "boolean"}, {"description", "true to mark, false to unmark"}, {"default", true}}}
		}}, {"required", QJsonArray{"transaction_id"}}}},
		Tool{"post_story", "Post a photo or video story from a local file, with caption, privacy, lifetime, pinning and an optional music track. A file that already fits the story format is sent as is; anything else is fitted on a 9:16 canvas and transcoded. Music turns a photo into a video story and replaces a video's own sound. Returns an upload_id to follow with list_story_uploads.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"file_path", QJsonObject{{"type", "string"}, {"description", "Local photo or video file"}}},
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "Channel to post to; omit for your own profile"}}},
			{"caption", QJsonObject{{"type", "string"}, {"description", "Plain-text caption"}}},
			{"privacy", QJsonObject{{"type", "string"}, {"description", "everyone, contacts, close_friends or selected"}, {"default", "everyone"}}},
			{"allow_user_ids", QJsonObject{{"type", "array"}, {"description", "Users who can see it (required for selected)"}, {"items", QJsonObject{{"type", "integer"}}}}},
			{"disallow_user_ids", QJsonObject{{"type", "array"}, {"description", "Users who cannot see it"}, {"items", QJsonObject{{"type", "integer"}}}}},
			{"period_hours", QJsonObject{{"type", "integer"}, {"description", "Lifetime: 6, 12, 24 or 48 hours"}, {"default", 24}}},
			{"pinned", QJsonObject{{"type", "boolean"}, {"description", "Keep it on the profile after it expires"}, {"default", true}}},
			{"protect_content", QJsonObject{{"type", "boolean"}, {"description", "Disallow forwarding and saving"}, {"default", false}}},
			{"music_path", QJsonObject{{"type", "string"}, {"description", "Local audio file to attach"}}},
			{"music_title", QJsonObject{{"type", "string"}, {"description", "Track title; defaults to the file name"}}},
			{"music_performer", QJsonObject{{"type", "string"}, {"description", "Track performer"}}}
		}}, {"required", QJsonArray{"file_path"}}}},
		Tool{"list_story_uploads", "List stories that are still preparing or uploading, with progress and any error.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
		}}}},
		Tool{"cancel_story_upload", "Cancel a story that is still preparing or uploading.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"upload_id", QJsonObject{{"type", "string"}, {"description", "upload_id from post_story or list_story_uploads"}}}
		}}, {"required", QJsonArray{"upload_id"}}}},
		Tool{"list_story_drafts", "List story drafts saved on this device (kept for 7 days).", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
		}}}},
		Tool{"save_story_draft", "Save a photo or video with a caption as a story draft on this device, to finish and post from the app. Drafts do not store privacy or pinning.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"file_path", QJsonObject{{"type", "string"}, {"description", "Local photo or video file"}}},
			{"caption", QJsonObject{{"type", "string"}, {"description", "Plain-text caption"}}},
			{"period_hours", QJsonObject{{"type", "integer"}, {"description", "Lifetime to preselect: 6, 12, 24 or 48 hours"}, {"default", 24}}}
		}}, {"required", QJsonArray{"file_path"}}}},
		Tool{"delete_story_draft", "Delete a story draft saved on this device.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"draft_id", QJsonObject{{"type", "string"}, {"description", "draft_id from list_story_drafts"}}}
		}}, {"required", QJsonArray{"draft_id"}}}},

		// FORUM TOPIC TOOLS
		Tool{"list_topics", "List a forum's topics with their unread counts. Passing query, icon_emoji_id or closed searches the server instead of the loaded list.", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"chat_id", QJsonObject{{"type", "integer"}, {"description", "The forum supergroup"}}},
			{"unread_only", QJsonObject{{"type", "boolean"}, {"description", "Return only topics with something unread (local list only)"}, {"default", false}}},
			{"query", QJsonObject{{"type", "string"}, {"description", "Search topic titles on the server"}}},
			{"icon_emoji_id", QJsonObject{{"type", "string"}, {"description", "Only topics with this custom emoji icon (server filter)"}}},
			{"closed", QJsonObject{{"type", "boolean"}, {"description", "Only closed (true) or open (false) topics (server filter)"}}},
			{"limit", QJsonObject{{"type", "integer"}, {"description", "How many topics to return"}, {"default", 100}}}
		}}, {"required", QJsonArray{"chat_id"}}}},

		Tool{"create_giveaway", "Create a Telegram Stars giveaway in a channel", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
			{"channel_id", QJsonObject{{"type", "integer"}, {"description", "Channel to host the giveaway"}}},
			{"stars_amount", QJsonObject{{"type", "integer"}, {"description", "Total stars to give away"}}},
			{"winners_count", QJsonObject{{"type", "integer"}, {"description", "Number of winners"}}},
			{"prize", QJsonObject{{"type", "string"}, {"description", "Prize description"}}},
			{"end_date", QJsonObject{{"type", "integer"}, {"description", "Unix timestamp when the giveaway ends"}}}
		}}, {"required", QJsonArray{"channel_id"}}}},
	};
	for (const auto &t : unlistedTools) {
		_tools.append(t);
	}
}

} // namespace MCP
