#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "Core/Utils/Uuid.hpp"
#include "IO/ProjectManifestIO.hpp"

namespace DefectStudio::Tests
{
	class ProjectManifestPathsTests : public testing::Test
	{
	protected:
		std::filesystem::path base = std::filesystem::temp_directory_path() / ("ds_manifest_" + ToString(GenerateUuid()));
		Path project = Path::FromResolved(base / "STUDIA" / "thesis" / "project");
		Path data = Path::FromResolved(base / "STUDIA" / "thesis" / "data");
		void SetUp() override
		{
			std::filesystem::create_directories(project.Native());
			std::filesystem::create_directories(data.Native());
		}
		void TearDown() override
		{
			std::error_code ignored;
			std::filesystem::remove_all(base, ignored);
		}
		[[nodiscard]] std::string ManifestText() const
		{
			std::ifstream input(ProjectManifestIO::ManifestPath(project).Native(), std::ios::binary);
			std::stringstream text;
			text << input.rdbuf();
			return text.str();
		}
	};

	TEST_F(ProjectManifestPathsTests, RootsAreStoredRelativeAndLoadedAbsolute)
	{
		ProjectManifest manifest = ProjectManifestIO::CreateNew("p");
		manifest.roots.push_back({"r1", data, ""});
		manifest.roots.push_back({"r2", project, ""});
		manifest.bulkDirectory = data;
		std::string error;
		ASSERT_TRUE(ProjectManifestIO::Save(project, manifest, error)) << error;
		EXPECT_EQ(ManifestText().find(base.string()), std::string::npos) << ManifestText();

		ProjectManifest loaded;
		ASSERT_TRUE(ProjectManifestIO::Load(project, loaded, error)) << error;
		ASSERT_EQ(loaded.roots.size(), 2u);
		EXPECT_EQ(loaded.roots[0].path, data);
		EXPECT_EQ(loaded.roots[1].path, project);
		EXPECT_EQ(loaded.bulkDirectory, data);
	}

	TEST_F(ProjectManifestPathsTests, DeadAbsoluteRootFromAMovedRepoIsFoundAgain)
	{
		// Written before the repo moved: an absolute path on the old machine layout.
		std::ofstream(ProjectManifestIO::ManifestPath(project).Native(), std::ios::binary)
			<< "uuid: u\nname: p\nroots:\n  - {id: r1, path: 'C:/ds-no-such-dir/Desktop/STUDIA/thesis/data', label: ''}\n";
		ProjectManifest loaded;
		std::string error;
		ASSERT_TRUE(ProjectManifestIO::Load(project, loaded, error)) << error;
		ASSERT_EQ(loaded.roots.size(), 1u);
		EXPECT_EQ(loaded.roots[0].path, data);
	}
} // namespace DefectStudio::Tests
