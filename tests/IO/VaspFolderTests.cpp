#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "Core/Utils/Uuid.hpp"
#include "IO/PoscarReader.hpp"
#include "IO/VaspFolder.hpp"

namespace DefectStudio::Tests
{
	class VaspFolderTests : public testing::Test
	{
	protected:
		Path root = Path::FromResolved(std::filesystem::temp_directory_path() / ("ds_vaspfolder_" + ToString(GenerateUuid())));
		void SetUp() override { std::filesystem::create_directories(root.Native()); }
		void TearDown() override
		{
			std::error_code ignored;
			std::filesystem::remove_all(root.Native(), ignored);
		}
		void Write(const Path &file, const std::string &text)
		{
			std::filesystem::create_directories(file.parent_path().Native());
			std::ofstream(file.Native(), std::ios::binary) << text;
		}
		[[nodiscard]] static std::string Read(const Path &file)
		{
			std::ifstream input(file.Native(), std::ios::binary);
			std::stringstream text;
			text << input.rdbuf();
			return text.str();
		}
	};

	TEST_F(VaspFolderTests, OutputsMakeAFolderACalculation)
	{
		const Path run = root / "run";
		Write(run / "INCAR", "ENCUT = 400\n");
		EXPECT_FALSE(VaspFolder::HoldsOutputs(run));
		EXPECT_FALSE(VaspFolder::IsProtectedFile(run / "INCAR"));
		Write(run / "CONTCAR", ""); // empty CONTCAR: VASP was started but wrote nothing yet
		EXPECT_FALSE(VaspFolder::HoldsOutputs(run));
		Write(run / "OSZICAR", "");
		EXPECT_TRUE(VaspFolder::HoldsOutputs(run));
		EXPECT_TRUE(VaspFolder::IsProtectedFile(run / "INCAR"));
		EXPECT_FALSE(VaspFolder::IsProtectedFile(run / "KPOINTS")); // a new file breaks nothing
	}

	TEST_F(VaspFolderTests, NextFreeSiblingSkipsTakenNames)
	{
		std::filesystem::create_directories((root / "relax").Native());
		std::filesystem::create_directories((root / "relax-2").Native());
		EXPECT_EQ(VaspFolder::NextFreeSibling(root / "relax").filename().Utf8(), "relax-3");
	}

	TEST_F(VaspFolderTests, InputCopyTakesContcarAndOverridesWithoutTouchingSource)
	{
		const Path source = root / "relax";
		Write(source / "INCAR", "ENCUT = 400\n");
		Write(source / "KPOINTS", "k\n");
		Write(source / "POSCAR", "start\n");
		Write(source / "CONTCAR", "relaxed\n");
		Write(source / "OUTCAR", "out\n");
		const Path target = root / "relax-2";
		std::string error;
		ASSERT_TRUE(VaspFolder::CreateInputCopy(source, target, true, {{"INCAR", "ENCUT = 520\n"}}, error)) << error;
		EXPECT_EQ(Read(target / "INCAR"), "ENCUT = 520\n");
		EXPECT_EQ(Read(target / "KPOINTS"), "k\n");
		EXPECT_EQ(Read(target / "POSCAR"), "relaxed\n");
		EXPECT_FALSE(std::filesystem::exists((target / "OUTCAR").Native()));
		EXPECT_FALSE(std::filesystem::exists((target / "POTCAR").Native()));
		EXPECT_EQ(Read(source / "INCAR"), "ENCUT = 400\n");

		EXPECT_FALSE(VaspFolder::CreateInputCopy(source, target, false, {}, error));
		EXPECT_EQ(Read(target / "INCAR"), "ENCUT = 520\n");
	}

	TEST_F(VaspFolderTests, PoscarReaderConvertsCartesianAndStripsPotcarSuffix)
	{
		const Path file = root / "POSCAR";
		Write(file, "test\n2.0\n2 0 0\n0 2 0\n0 0 2\nC Ge_d\n1 1\nSelective dynamics\nCartesian\n"
					"0 0 0 T T T\n1 0.5 0 F F F\n"); // Cartesian is scaled too: (2, 1, 0) A in a 4 A cube
		const auto header = ReadPoscarStructure(file);
		ASSERT_TRUE(header.has_value());
		EXPECT_EQ(header->species, (std::vector<std::string>{"C", "Ge"}));
		EXPECT_DOUBLE_EQ(header->lattice[0].x, 4.0);
		EXPECT_DOUBLE_EQ(header->fractional[1].x, 0.5);
		EXPECT_DOUBLE_EQ(header->fractional[1].y, 0.25);
	}
} // namespace DefectStudio::Tests
