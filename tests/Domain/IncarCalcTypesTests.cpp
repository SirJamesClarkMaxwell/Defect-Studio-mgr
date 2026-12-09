#include <gtest/gtest.h>

#include <filesystem>

#include "Domain/Vasp/IncarCalcTypes.hpp"
#include "IO/IncarCalcTypesIO.hpp"
#include "IO/IncarTagsIO.hpp"

namespace DefectStudio::Tests
{
	using namespace Vasp;

	TEST(IncarCalcTypesTests, RequirementRules)
	{
		EXPECT_FALSE(CheckRequirement({"EDIFFG", "*"}, "-0.01"));
		EXPECT_TRUE(CheckRequirement({"EDIFFG", "*"}, std::nullopt));
		EXPECT_FALSE(CheckRequirement({"IBRION", "1|2|3"}, "2"));
		EXPECT_TRUE(CheckRequirement({"IBRION", "1|2|3"}, "-1"));
		EXPECT_FALSE(CheckRequirement({"NSW", ">0"}, "200"));
		EXPECT_TRUE(CheckRequirement({"NSW", ">0"}, "0"));
		EXPECT_FALSE(CheckRequirement({"EDIFF", "<=1E-7"}, "1d-8"));
		EXPECT_TRUE(CheckRequirement({"EDIFF", "<=1E-7"}, "1E-6"));
		EXPECT_FALSE(CheckRequirement({"LVHAR", ".TRUE."}, "T"));
		EXPECT_TRUE(CheckRequirement({"LVHAR", ".TRUE."}, ".FALSE."));
		EXPECT_FALSE(CheckRequirement({"PREC", "Accurate"}, "accurate"));
		EXPECT_FALSE(CheckRequirement({"EDIFF", "1E-6"}, "0.000001"));
	}

	TEST(IncarCalcTypesTests, MarkerCommentRoundTripsAndKeepsTheRest)
	{
		IncarDocument document = IncarDocument::Parse("ENCUT = 500  # cutoff\nISMEAR = 0\n");
		EXPECT_FALSE(document.GetMarker(CalcTypeMarkerKey));
		document.SetMarker(CalcTypeMarkerKey, "relax");
		EXPECT_EQ(document.Serialize(), "# DefectStudio: typ = relax\nENCUT = 500  # cutoff\nISMEAR = 0\n");

		IncarDocument reread = IncarDocument::Parse(document.Serialize());
		EXPECT_EQ(reread.GetMarker(CalcTypeMarkerKey), "relax");
		EXPECT_FALSE(reread.Has("DEFECTSTUDIO"));
		reread.SetMarker(CalcTypeMarkerKey, "scf");
		EXPECT_EQ(reread.GetMarker(CalcTypeMarkerKey), "scf");
		reread.SetMarker(AddonsMarkerKey, "triplet");
		EXPECT_EQ(reread.Serialize(),
			"# DefectStudio: typ = scf\n# DefectStudio: dodatki = triplet\nENCUT = 500  # cutoff\nISMEAR = 0\n");
		reread.SetMarker(AddonsMarkerKey, "");
		reread.SetMarker(CalcTypeMarkerKey, "");
		EXPECT_EQ(reread.Serialize(), "ENCUT = 500  # cutoff\nISMEAR = 0\n");
	}

	TEST(IncarCalcTypesTests, FillWritesTemplateValuesOfUnmetRequirementsOnly)
	{
		const IncarCalcType relax{"relax", "Relaksacja", "", false, "",
			{{"IBRION", "2"}, {"NSW", "200"}, {"EDIFFG", "-0.01"}, {"ISMEAR", "0"}},
			{{"IBRION", "1|2|3"}, {"NSW", ">0"}, {"EDIFFG", "*"}}};
		IncarDocument document = IncarDocument::Parse("IBRION = 1\nNSW = 0\n");
		EXPECT_EQ(CheckCalcType(document, relax).size(), 2u);
		EXPECT_EQ(FillRequiredFromTemplate(document, relax), 2);
		EXPECT_EQ(document.Get("IBRION"), "1"); // already fine, untouched
		EXPECT_EQ(document.Get("NSW"), "200");
		EXPECT_EQ(document.Get("EDIFFG"), "-0.01");
		EXPECT_FALSE(document.Has("ISMEAR")); // not required
		EXPECT_TRUE(CheckCalcType(document, relax).empty());
		const std::vector<IncarCalcType> types{relax};
		EXPECT_EQ(GuessCalcType(document, types), &types.front());
		EXPECT_EQ(GuessCalcType(IncarDocument::Parse("NSW = 0\n"), types), nullptr);
	}

	// Every shipped type: the template meets every requirement it sets a value for (so "Szablon…" leaves no error
	// there; requirements without a template value, FERWE/FERDO, are written by hand), every tag it names is in the
	// tag database, and the addons of a group are really exclusive.
	TEST(IncarCalcTypesTests, ShippedTypesAreConsistent)
	{
		std::filesystem::path root = std::filesystem::current_path();
		while (!std::filesystem::exists(root / "install/app/data/vasp/calc_types.yaml") && root != root.parent_path())
			root = root.parent_path();
		std::vector<IncarCalcType> types;
		std::string error;
		ASSERT_TRUE(IncarCalcTypesIO::Load(Path::FromResolved(root / "install/app/data/vasp/calc_types.yaml"), types, error)) << error;
		IncarTagDatabase database;
		ASSERT_TRUE(IncarTagsIO::Load(Path::FromResolved(root / "install/app/data/vasp/incar_tags.yaml"), database, error)) << error;
		ASSERT_GE(types.size(), 15u);
		IncarDocument spin;
		SetAddon(spin, types, "singlet", true);
		SetAddon(spin, types, "hse06", true);
		SetAddon(spin, types, "triplet", true);
		EXPECT_EQ(ActiveAddons(spin), (std::vector<std::string>{"hse06", "triplet"}));
		SetAddon(spin, types, "hse06", false);
		EXPECT_EQ(spin.GetMarker(AddonsMarkerKey), "triplet");
		for (const IncarCalcType &type : types)
		{
			IncarDocument document;
			for (const auto &[tag, value] : type.templateTags)
			{
				document.Set(tag, value);
				EXPECT_TRUE(database.contains(tag)) << type.id << ": " << tag;
			}
			for (const IncarProblem &problem : CheckCalcType(document, type))
				if (document.Has(problem.tag))
					ADD_FAILURE() << type.id << ": " << problem.tag << " " << problem.message;
			for (const IncarRequirement &requirement : type.required)
				EXPECT_TRUE(database.contains(requirement.tag)) << type.id << ": " << requirement.tag;
		}
	}
} // namespace DefectStudio::Tests
