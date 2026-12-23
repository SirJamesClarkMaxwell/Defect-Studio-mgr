#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "Core/Platform/ProcessRunner.hpp"
#include "Core/Utils/Uuid.hpp"
#include "IO/ProjectSync.hpp"

namespace DefectStudio::Tests
{
	// Two computers = two folders, the server = a third one. Uses the installed git, no network.
	class ProjectSyncTests : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			Platform::ProcessRunOptions options;
			options.executable = Path("git");
			options.arguments = {"config", "user.email"};
			const auto result = Platform::RunProcess(options);
			if (!result || result.Value().exitCode != 0)
				GTEST_SKIP() << "git with a user identity is needed";
			std::filesystem::create_directories(m_Base / "pc");
			std::filesystem::create_directories(m_Base / "laptop");
		}
		void TearDown() override
		{
			std::error_code error; // git marks its objects read-only
			for (auto entry = std::filesystem::recursive_directory_iterator(m_Base, error); !error && entry != std::filesystem::recursive_directory_iterator(); entry.increment(error))
				std::filesystem::permissions(entry->path(), std::filesystem::perms::owner_all, std::filesystem::perm_options::add, error), error.clear();
			std::filesystem::remove_all(m_Base, error);
		}
		void Write(const std::string &file, const std::string &text) { std::ofstream(m_Base / file, std::ios::binary) << text; }
		[[nodiscard]] std::string Read(const std::string &file)
		{
			std::ifstream stream(m_Base / file, std::ios::binary);
			return {std::istreambuf_iterator<char>(stream), {}};
		}
		ProjectSyncState Run(const std::string &computer, ProjectSyncAction action)
		{
			return RunProjectSync(Path(m_Base / computer), action, Path(m_Base / "serwer" / "projekt.git").Utf8());
		}

		std::filesystem::path m_Base = std::filesystem::temp_directory_path() / ("ds_sync_" + ToString(GenerateUuid()));
	};

	TEST_F(ProjectSyncTests, ChangesTravelThroughASharedFolder)
	{
		EXPECT_FALSE(Run("pc", ProjectSyncAction::Status).repository);
		Write("pc/energetics.yaml", "gap: 5.9\r\n"); // CRLF must arrive as CRLF
		Write("pc/manifest.yaml", "name: hBN\n");
		auto state = Run("pc", ProjectSyncAction::SetUp);
		ASSERT_EQ(state.error, "");
		EXPECT_TRUE(state.repository);
		EXPECT_TRUE(state.changed.empty());

		// The laptop already has an older copy: its files stay as local changes, missing ones arrive.
		Write("laptop/energetics.yaml", "gap: 5.7\n");
		state = Run("laptop", ProjectSyncAction::SetUp);
		ASSERT_EQ(state.error, "");
		EXPECT_EQ(Read("laptop/energetics.yaml"), "gap: 5.7\n");
		EXPECT_EQ(Read("laptop/manifest.yaml"), "name: hBN\n");
		EXPECT_EQ(state.changed, (std::vector<std::string>{"energetics.yaml"}));

		ASSERT_EQ(Run("laptop", ProjectSyncAction::Send).error, "");
		state = Run("pc", ProjectSyncAction::Check);
		EXPECT_EQ(state.behind, 1);
		state = Run("pc", ProjectSyncAction::Receive);
		ASSERT_EQ(state.error, "");
		EXPECT_TRUE(state.filesChanged);
		EXPECT_EQ(state.behind, 0);
		EXPECT_EQ(Read("pc/energetics.yaml"), "gap: 5.7\n");
	}

	TEST_F(ProjectSyncTests, AFileChangedOnBothSidesIsNeverMergedSilently)
	{
		Write("pc/energetics.yaml", "a: 1\nb: 1\nc: 1\nd: 1\ne: 1\n");
		ASSERT_EQ(Run("pc", ProjectSyncAction::SetUp).error, "");
		ASSERT_EQ(Run("laptop", ProjectSyncAction::SetUp).error, "");
		Write("laptop/energetics.yaml", "a: 2\nb: 1\nc: 1\nd: 1\ne: 1\n"); // line merge would accept both
		Write("laptop/nowy.yaml", "x\n");
		ASSERT_EQ(Run("laptop", ProjectSyncAction::Send).error, "");
		const std::string mine = "a: 1\nb: 1\nc: 1\nd: 1\ne: 2\n";
		Write("pc/energetics.yaml", mine);

		EXPECT_NE(Run("pc", ProjectSyncAction::Send).error, ""); // older than the server: refused
		auto state = Run("pc", ProjectSyncAction::Receive);
		EXPECT_EQ(state.error, "");
		EXPECT_EQ(state.conflicts, (std::vector<std::string>{"energetics.yaml"}));
		EXPECT_FALSE(state.filesChanged);
		EXPECT_EQ(Read("pc/energetics.yaml"), mine);
		EXPECT_FALSE(std::filesystem::exists(m_Base / "pc/nowy.yaml")); // nothing half done

		state = Run("pc", ProjectSyncAction::KeepMine);
		EXPECT_EQ(state.error, "");
		EXPECT_EQ(Read("pc/energetics.yaml"), mine);
		EXPECT_EQ(Read("pc/nowy.yaml"), "x\n"); // the other files still arrive
		ASSERT_EQ(Run("pc", ProjectSyncAction::Send).error, "");

		Write("laptop/energetics.yaml", "a: 3\n");
		state = Run("laptop", ProjectSyncAction::Receive);
		EXPECT_EQ(state.conflicts.size(), 1u);
		state = Run("laptop", ProjectSyncAction::TakeRemote);
		EXPECT_EQ(state.error, "");
		EXPECT_EQ(Read("laptop/energetics.yaml"), mine);
	}

	TEST_F(ProjectSyncTests, OpenTabsNeverAskAndErrorsAreReported)
	{
		Write("pc/project_windows.txt", "a\n");
		ASSERT_EQ(Run("pc", ProjectSyncAction::SetUp).error, "");
		ASSERT_EQ(Run("laptop", ProjectSyncAction::SetUp).error, "");
		Write("laptop/project_windows.txt", "b\n");
		ASSERT_EQ(Run("laptop", ProjectSyncAction::Send).error, "");
		Write("pc/project_windows.txt", "c\n");
		const auto state = Run("pc", ProjectSyncAction::Receive);
		EXPECT_EQ(state.error, "");
		EXPECT_TRUE(state.conflicts.empty());
		EXPECT_EQ(Read("pc/project_windows.txt"), "c\n");

		// A folder with other files in it is not turned into a server.
		std::filesystem::create_directories(m_Base / "zajety");
		Write("zajety/OUTCAR", "x");
		std::filesystem::create_directories(m_Base / "trzeci");
		EXPECT_NE(RunProjectSync(Path(m_Base / "trzeci"), ProjectSyncAction::SetUp, Path(m_Base / "zajety").Utf8()).error, "");
		EXPECT_FALSE(std::filesystem::exists(m_Base / "trzeci/.git"));

		Write("trzeci/energetics.sync-conflict-20261223-101010-ABCDEFG.yaml", "x");
		std::filesystem::create_directories(m_Base / ".stfolder");
		const auto syncthing = RunProjectSync(Path(m_Base / "trzeci"), ProjectSyncAction::Status);
		EXPECT_TRUE(syncthing.syncthing);
		EXPECT_EQ(syncthing.syncthingCopies.size(), 1u);
	}
} // namespace DefectStudio::Tests
