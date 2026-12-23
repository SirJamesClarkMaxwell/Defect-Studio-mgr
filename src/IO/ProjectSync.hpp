#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Core/Utils/Path.hpp"

namespace DefectStudio
{
	// Task 137: keeping a project folder the same on several computers. The folder is its own git
	// repository with one remote, which is either an address (a private repository on GitHub ...) or
	// a folder both computers see (the PC over Tailscale, a network drive); the latter is created here.
	// Syncthing needs no action from the app, only its conflict copies are listed.
	// Nothing is ever lost: local files are committed before anything is merged, and both sides stay
	// in the history whichever is kept.
	enum class ProjectSyncAction
	{
		Status,      // local only, no network
		Check,       // Status after asking the remote
		SetUp,       // makes the repository and connects it; joins a remote that already has the project
		Send,        // commit + push
		Receive,     // commit + merge; stops with `conflicts` when both sides changed one file
		KeepMine,    // Receive, my version of every file changed on both sides
		TakeRemote   // Receive, the remote's version of those files
	};

	struct ProjectSyncState
	{
		bool repository = false;              // the project folder itself is one
		std::string remote;
		std::vector<std::string> changed;     // local files not committed yet
		int ahead = 0, behind = 0;            // commits against the remote, as of the last contact
		std::vector<std::string> conflicts;   // changed on both sides (Receive)
		std::vector<std::string> syncthingCopies; // "*.sync-conflict-*"
		bool syncthing = false;               // inside a Syncthing folder (.stfolder)
		bool filesChanged = false;            // the action changed project files: reload the project
		std::string error;
	};

	// Runs git (the installed one, with its stored logins). `remote` is used by SetUp only.
	[[nodiscard]] ProjectSyncState RunProjectSync(const Path &project, ProjectSyncAction action,
		const std::string &remote = {}, const std::function<bool()> &shouldCancel = {});
} // namespace DefectStudio
