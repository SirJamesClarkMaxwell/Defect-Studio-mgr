#include <gtest/gtest.h>

#include <string>

#include "Domain/Vasp/IncarDocument.hpp"

namespace DefectStudio::Tests
{
	using Vasp::IncarDocument;

	namespace
	{
		const std::string kIncar = "# relax\r\n"
								   "SYSTEM = GeV q-1\r\n"
								   "encut = 600   ! cutoff\r\n"
								   "ISPIN = 2; NELM = 60\r\n"
								   "\r\n"
								   "MAGMOM = 510*0 \\\r\n"
								   "  1\r\n"
								   "ENCUT = 400\r\n";
	}

	TEST(IncarDocumentTests, UntouchedDocumentRoundTripsByteForByte)
	{
		EXPECT_EQ(IncarDocument::Parse(kIncar).Serialize(), kIncar);
		EXPECT_EQ(IncarDocument::Parse("A=1").Serialize(), "A=1");
	}

	TEST(IncarDocumentTests, ReadsFirstOccurrenceCaseInsensitiveAndJoinedLines)
	{
		const IncarDocument document = IncarDocument::Parse(kIncar);
		EXPECT_EQ(document.Get("ENCUT"), "600");
		EXPECT_EQ(document.Get("Encut"), "600");
		EXPECT_EQ(document.Get("NELM"), "60");
		EXPECT_EQ(document.Get("SYSTEM"), "GeV q-1");
		EXPECT_EQ(document.Get("MAGMOM"), "510*0    1");
		EXPECT_FALSE(document.Has("LORBIT"));
		EXPECT_EQ(document.DuplicateTags(), std::vector<std::string>{"ENCUT"});
	}

	TEST(IncarDocumentTests, SetRewritesOnlyTheEditedLineAndKeepsItsComment)
	{
		IncarDocument document = IncarDocument::Parse(kIncar);
		document.Set("encut", "520");
		document.Set("NELM", "60"); // same value: line stays as written
		document.Set("LORBIT", "11");
		const std::string expected = "# relax\r\n"
									 "SYSTEM = GeV q-1\r\n"
									 "ENCUT = 520  ! cutoff\r\n"
									 "ISPIN = 2; NELM = 60\r\n"
									 "\r\n"
									 "MAGMOM = 510*0 \\\r\n"
									 "  1\r\n"
									 "ENCUT = 400\r\n"
									 "LORBIT = 11\n";
		EXPECT_EQ(document.Serialize(), expected);
	}

	TEST(IncarDocumentTests, RemoveDropsEveryOccurrenceAndEmptyLines)
	{
		IncarDocument document = IncarDocument::Parse(kIncar);
		document.Remove("ENCUT");
		document.Remove("ISPIN");
		EXPECT_FALSE(document.Has("ENCUT"));
		EXPECT_EQ(document.Serialize(), "# relax\r\n"
										"SYSTEM = GeV q-1\r\n"
										"! cutoff\r\n"
										"NELM = 60\r\n"
										"\r\n"
										"MAGMOM = 510*0 \\\r\n"
										"  1\r\n");
	}

	TEST(IncarDocumentTests, QuotedHashIsNotAComment)
	{
		const IncarDocument document = IncarDocument::Parse("SYSTEM = \"a # b\" # note\n");
		EXPECT_EQ(document.Get("SYSTEM"), "\"a # b\"");
	}

	TEST(IncarDocumentTests, ParsesValuesInVaspForms)
	{
		EXPECT_EQ(Vasp::ParseIncarBool(".TRUE."), true);
		EXPECT_EQ(Vasp::ParseIncarBool(" f "), false);
		EXPECT_EQ(Vasp::ParseIncarBool(".t."), true);
		EXPECT_FALSE(Vasp::ParseIncarBool("yes").has_value());
		EXPECT_EQ(Vasp::ParseIncarInt("+12"), 12);
		EXPECT_FALSE(Vasp::ParseIncarInt("1.5").has_value());
		EXPECT_DOUBLE_EQ(*Vasp::ParseIncarFloat("1D-5"), 1e-5);
		EXPECT_DOUBLE_EQ(*Vasp::ParseIncarFloat("-.1E-01"), -0.01);
		EXPECT_FALSE(Vasp::ParseIncarFloat("abc").has_value());
		EXPECT_EQ(*Vasp::ExpandIncarArray("2*0 1  3*-1"), (std::vector<std::string>{"0", "0", "1", "-1", "-1", "-1"}));
		EXPECT_FALSE(Vasp::ExpandIncarArray("x*2").has_value());
		EXPECT_FALSE(Vasp::ExpandIncarArray("3*").has_value());
	}
} // namespace DefectStudio::Tests
