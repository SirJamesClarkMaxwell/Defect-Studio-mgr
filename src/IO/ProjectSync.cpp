#include "Core/dspch.hpp"

#include "IO/ProjectSync.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <stdexcept>

#include "Core/Platform/ProcessRunner.hpp"
#include "IO/TextFileIO.hpp"

namespace DefectStudio
{
	namespace
	{
		// Open tabs and camera views differ on every computer: never worth a question.
		constexpr const char *kWindowsFile = "project_windows.txt";

		std::string Trimmed(std::string text)
		{
			while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' '))
				text.pop_back();
			return text;
		}

		std::vector<std::string> Lines(const std::string &text)
		{
			std::vector<std::string> lines;
			std::istringstream stream(text);
			for (std::string line; std::getline(stream, line);)
				if (line = Trimmed(std::move(line)); !line.empty())
					lines.push_back(std::move(line));
			return lines;
		}

		class Git
		{
		public:
			Git(const Path &project, const std::function<bool()> &shouldCancel) : m_Project(project), m_ShouldCancel(shouldCancel) {}

			[[nodiscard]] Platform::ProcessRunResult Try(std::vector<std::string> arguments) const
			{
				Platform::ProcessRunOptions options;
				options.executable = Path("git");
				options.arguments = {"-c", "core.quotepath=false", "-c", "core.autocrlf=false"};
				options.arguments.insert(options.arguments.end(), std::make_move_iterator(arguments.begin()), std::make_move_iterator(arguments.end()));
				options.workingDirectory = m_Project;
				options.timeout = std::chrono::minutes(3); // a login window may be waiting for the user
				options.shouldCancel = m_ShouldCancel;
				auto result = Platform::RunProcess(options);
				if (!result)
					throw std::runtime_error("Nie można uruchomić gita: " + result.Error().technicalDetails);
				if (result.Value().timedOut || result.Value().cancelled)
					throw std::runtime_error(result.Value().timedOut ? "git nie odpowiedział w 3 minuty." : "Przerwano.");
				return result.Value();
			}

			std::string Run(std::vector<std::string> arguments) const
			{
				const std::string name = arguments.front();
				const auto result = Try(std::move(arguments));
				if (result.exitCode != 0)
					throw std::runtime_error("git " + name + ": " + Trimmed(result.standardError.empty() ? result.standardOutput : result.standardError));
				return Trimmed(result.standardOutput);
			}

			[[nodiscard]] bool Has(const std::string &revision) const
			{
				return Try({"rev-parse", "--verify", "--quiet", revision}).exitCode == 0;
			}

		private:
			const Path &m_Project;
			const std::function<bool()> &m_ShouldCancel;
		};

		[[nodiscard]] bool IsRepository(const Path &project)
		{
			std::error_code error;
			return std::filesystem::exists(project.Native() / ".git", error);
		}

		[[nodiscard]] bool IsAddress(const std::string &remote) // "https://...", "git@host:..."; "C:/x" is a folder
		{
			const std::size_t colon = remote.find(':');
			return remote.find("://") != std::string::npos || (colon != std::string::npos && colon > 1);
		}

		// Everything local becomes a commit, so no merge can lose it.
		void Commit(const Git &git)
		{
			git.Run({"add", "-A"});
			if (git.Try({"diff", "--cached", "--quiet"}).exitCode == 0)
				return;
			const char *computer = std::getenv("COMPUTERNAME");
			git.Run({"commit", "-q", "-m", std::string("Defect Studio: ") + (computer ? computer : "projekt")});
		}

		void MakeSharedFolder(const Git &git, const std::string &remote)
		{
			const std::filesystem::path folder = Path::FromUtf8(remote).Native();
			if (std::filesystem::exists(folder / "HEAD"))
				return;
			if (std::filesystem::exists(folder) && !std::filesystem::is_empty(folder))
				throw std::runtime_error("Folder " + remote + " nie jest pusty. Wskaż pusty albo nowy.");
			std::filesystem::create_directories(folder);
			git.Run({"init", "-q", "--bare", "-b", "main", remote});
		}

		void SetUp(const Path &project, const Git &git, const std::string &remote, ProjectSyncState &state)
		{
			if (remote.empty())
				throw std::runtime_error("Podaj adres repozytorium albo folder.");
			if (!IsAddress(remote))
				MakeSharedFolder(git, remote);
			if (!IsRepository(project))
				git.Run({"init", "-q", "-b", "main"});
			std::string error;
			// Whole files only: two YAML edits merged line by line could give a file nobody wrote.
			if (const Path file = project / ".gitattributes"; !std::filesystem::exists(file.Native()) && !TextFileIO::Save(file, "* -text -merge\n", error))
				throw std::runtime_error(error);
			if (const Path file = project / ".gitignore"; !std::filesystem::exists(file.Native()) && !TextFileIO::Save(file, "*.bak*\n*.tmp\n*.sync-conflict-*\n.stfolder/\n.stversions/\n", error))
				throw std::runtime_error(error);
			if (git.Try({"remote", "get-url", "origin"}).exitCode == 0)
				git.Run({"remote", "set-url", "origin", remote});
			else
				git.Run({"remote", "add", "origin", remote});
			git.Run({"fetch", "-q", "origin"});
			if (!git.Has("origin/main"))
			{
				Commit(git);
				git.Run({"push", "-q", "-u", "origin", "HEAD:main"});
			}
			else if (!git.Has("HEAD"))
			{
				// The project is already there (second computer): take its history, keep the local
				// files as changes and add only the files that are missing here.
				git.Run({"reset", "-q", "origin/main"});
				(void)git.Try({"checkout-index", "-a", "-q"}); // exit code 1 = some files were here already
				if (const std::string missing = git.Run({"ls-files", "-d"}); !missing.empty())
					throw std::runtime_error("Nie udało się zapisać plików: " + missing);
				state.filesChanged = true;
			}
		}

		void Receive(const Git &git, const ProjectSyncAction action, ProjectSyncState &state)
		{
			Commit(git);
			git.Run({"fetch", "-q", "origin"});
			const std::string before = git.Run({"rev-parse", "HEAD"});
			const auto merge = [&](const ProjectSyncAction side) {
				std::vector<std::string> arguments{"merge", "-q", "--no-edit"};
				if (side != ProjectSyncAction::Receive)
					arguments.insert(arguments.end(), {"-X", side == ProjectSyncAction::KeepMine ? "ours" : "theirs"});
				arguments.push_back("origin/main");
				const auto result = git.Try(std::move(arguments));
				if (result.exitCode == 0)
					return true;
				state.conflicts = Lines(git.Run({"diff", "--name-only", "--diff-filter=U"}));
				const std::string reason = Trimmed(result.standardError.empty() ? result.standardOutput : result.standardError);
				(void)git.Try({"merge", "--abort"});
				if (state.conflicts.empty())
					throw std::runtime_error("git merge: " + reason);
				return false;
			};
			bool merged = merge(action);
			if (!merged && state.conflicts == std::vector<std::string>{kWindowsFile} && action == ProjectSyncAction::Receive)
				merged = merge(ProjectSyncAction::KeepMine);
			if (merged)
				state.conflicts.clear();
			state.filesChanged = git.Run({"rev-parse", "HEAD"}) != before;
		}

		void ReadSyncthing(const Path &project, ProjectSyncState &state)
		{
			std::error_code error;
			for (std::filesystem::path folder = project.Native(); !folder.empty(); folder = folder.parent_path())
			{
				state.syncthing = state.syncthing || std::filesystem::exists(folder / ".stfolder", error);
				if (folder == folder.parent_path())
					break;
			}
			for (auto entry = std::filesystem::recursive_directory_iterator(project.Native(), std::filesystem::directory_options::skip_permission_denied, error);
				 !error && entry != std::filesystem::recursive_directory_iterator(); entry.increment(error))
			{
				if (entry->path().filename() == ".git")
					entry.disable_recursion_pending();
				else if (const std::string name = Path(entry->path().filename()).Utf8(); name.find(".sync-conflict-") != std::string::npos)
					state.syncthingCopies.push_back(Path(entry->path().lexically_relative(project.Native())).Utf8());
			}
		}
	} // namespace

	ProjectSyncState RunProjectSync(const Path &project, const ProjectSyncAction action,
		const std::string &remote, const std::function<bool()> &shouldCancel)
	{
		ProjectSyncState state;
		const Git git(project, shouldCancel);
		try
		{
			ReadSyncthing(project, state);
			if (action == ProjectSyncAction::SetUp)
				SetUp(project, git, remote, state);
			else if (IsRepository(project))
				switch (action)
				{
				case ProjectSyncAction::Check: git.Run({"fetch", "-q", "origin"}); break;
				case ProjectSyncAction::Send:
					git.Run({"fetch", "-q", "origin"});
					Commit(git);
					if (git.Run({"rev-list", "--count", "HEAD..origin/main"}) != "0")
						throw std::runtime_error("Na drugim komputerze zapisano nowsze zmiany. Najpierw pobierz.");
					git.Run({"push", "-q", "origin", "HEAD:main"});
					break;
				case ProjectSyncAction::Receive:
				case ProjectSyncAction::KeepMine:
				case ProjectSyncAction::TakeRemote: Receive(git, action, state); break;
				default: break;
				}
		}
		catch (const std::exception &exception)
		{
			state.error = exception.what();
		}
		// The state after the action, also after a failed one.
		try
		{
			state.repository = IsRepository(project);
			if (!state.repository)
				return state;
			if (const auto result = git.Try({"remote", "get-url", "origin"}); result.exitCode == 0)
				state.remote = Trimmed(result.standardOutput);
			for (const auto &line : Lines(git.Try({"status", "--porcelain", "-uall"}).standardOutput))
				state.changed.push_back(line.size() > 3 ? line.substr(3) : line);
			if (git.Has("HEAD") && git.Has("origin/main"))
				std::istringstream(git.Run({"rev-list", "--left-right", "--count", "HEAD...origin/main"})) >> state.ahead >> state.behind;
		}
		catch (const std::exception &exception)
		{
			if (state.error.empty())
				state.error = exception.what();
		}
		return state;
	}
} // namespace DefectStudio
