#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>

#include "Domain/Vasp/IncarValidation.hpp"
#include "IO/IncarTagsIO.hpp"

namespace DefectStudio::Tests
{
	using namespace Vasp;

	namespace
	{
		IncarTagDatabase Database()
		{
			IncarTagDatabase database;
			const auto add = [&](std::string tag, IncarTagType type, std::vector<std::string> allowed = {}) {
				IncarTagInfo info;
				info.tag = tag;
				info.type = type;
				info.allowed = std::move(allowed);
				database[tag] = info;
			};
			add("ENCUT", IncarTagType::Float);
			add("ISPIN", IncarTagType::Int, {"1", "2"});
			add("MAGMOM", IncarTagType::FloatArray);
			add("LHFCALC", IncarTagType::Bool);
			add("ALGO", IncarTagType::String, {"NORMAL", "FAST", "ALL", "DAMPED"});
			add("NSW", IncarTagType::Int);
			add("IBRION", IncarTagType::Int);
			add("ISMEAR", IncarTagType::Int);
			add("ICHARG", IncarTagType::Int);
			add("LDAU", IncarTagType::Bool);
			add("LDAUU", IncarTagType::FloatArray);
			return database;
		}

		[[nodiscard]] bool HasProblem(const std::vector<IncarProblem> &problems, std::string_view tag)
		{
			return std::any_of(problems.begin(), problems.end(), [&](const IncarProblem &p) { return p.tag == tag; });
		}
	} // namespace

	TEST(IncarValidationTests, CleanRelaxHasNoProblems)
	{
		const IncarDocument document = IncarDocument::Parse("ENCUT = 520\nISPIN = 2\nMAGMOM = 3*0 1\nNSW = 100\nIBRION = 2\n");
		IncarContext context;
		context.atomCount = 4;
		EXPECT_TRUE(ValidateIncar(document, Database(), context).empty());
	}

	TEST(IncarValidationTests, FlagsTypesAllowedValuesUnknownAndDuplicateTags)
	{
		const IncarDocument document =
			IncarDocument::Parse("ENCUT = abc\nISPIN = 3\nALGO = fast\nFOO = 1\nNSW = 0\nNSW = 1D0\n");
		const auto problems = ValidateIncar(document, Database(), {});
		EXPECT_TRUE(HasProblem(problems, "ENCUT"));
		EXPECT_TRUE(HasProblem(problems, "ISPIN"));
		EXPECT_FALSE(HasProblem(problems, "ALGO")); // case-insensitive
		EXPECT_TRUE(HasProblem(problems, "FOO"));
		EXPECT_EQ(std::count_if(problems.begin(), problems.end(), [](const IncarProblem &p) { return p.tag == "NSW"; }), 1);
	}

	TEST(IncarValidationTests, ConsistencyChecksUseTheFolder)
	{
		IncarContext context;
		context.atomCount = 4;
		context.speciesCount = 2;
		const IncarDocument document = IncarDocument::Parse(
			"MAGMOM = 2*1\nLHFCALC = .TRUE.\nALGO = Fast\nNSW = 50\nIBRION = 2\nISMEAR = -5\nICHARG = 11\n"
			"LDAU = T\nLDAUU = 0 4 0\n");
		const auto problems = ValidateIncar(document, Database(), context);
		for (const char *tag : {"MAGMOM", "ALGO", "ISMEAR", "ICHARG", "LDAUU"})
			EXPECT_TRUE(HasProblem(problems, tag)) << tag;

		context.hasChgcar = true;
		EXPECT_FALSE(HasProblem(ValidateIncar(IncarDocument::Parse("ICHARG = 11\n"), Database(), context), "ICHARG"));
		EXPECT_TRUE(HasProblem(ValidateIncar(IncarDocument::Parse("NSW = 20\n"), Database(), context), "IBRION"));
	}

	TEST(IncarValidationTests, ShippedTagDatabaseLoads)
	{
		std::filesystem::path root = std::filesystem::current_path();
		while (!std::filesystem::exists(root / "install/app/data/vasp/incar_tags.yaml") && root != root.parent_path())
			root = root.parent_path();
		IncarTagDatabase database;
		std::string error;
		ASSERT_TRUE(IncarTagsIO::Load(Path::FromResolved(root / "install/app/data/vasp/incar_tags.yaml"), database, error)) << error;
		EXPECT_GT(database.size(), 80u);
		ASSERT_TRUE(database.contains("LVHAR"));
		EXPECT_EQ(database.at("LVHAR").type, IncarTagType::Bool);
		EXPECT_FALSE(CheckIncarValue(database.at("PREC"), "accurate").has_value());
		EXPECT_FALSE(CheckIncarValue(database.at("LREAL"), "Auto").has_value());
		EXPECT_FALSE(CheckIncarValue(database.at("IBRION"), "6").has_value());
		EXPECT_TRUE(CheckIncarValue(database.at("IBRION"), "9").has_value());
		for (const auto &[tag, info] : database)
			EXPECT_FALSE(info.category.empty() || info.description.empty()) << tag;
	}
} // namespace DefectStudio::Tests
