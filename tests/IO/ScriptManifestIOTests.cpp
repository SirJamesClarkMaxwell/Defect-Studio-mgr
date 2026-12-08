#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "Domain/Scripts/ScriptManifest.hpp"
#include "IO/ScriptManifestIO.hpp"

namespace DefectStudio::Tests
{
	namespace
	{
		constexpr const char *FullManifest = R"py("""
---
name: Zbierz energie
description: Opis
category: VASP
target: folder
params:
  - {name: pattern, type: string, default: "OUTCAR", label: "Plik"}
  - {name: depth, type: int, default: 4, min: 1, max: 20}
  - {name: sigma, type: float, default: 0.05}
  - {name: strict, type: bool, default: false}
  - {name: mode, type: choice, default: a, choices: [a, b]}
  - {name: dir, type: folder}
  - {name: input, type: file}
outputs: [tsv]
---
Free text.
"""
import argparse
)py";

		void WriteFile(const std::filesystem::path &path, const std::string &text)
		{
			std::ofstream(path, std::ios::binary) << text;
		}
	} // namespace

	TEST(ScriptManifestIOTests, ParsesEveryParamType)
	{
		const auto parsed = ScriptManifestIO::Parse(FullManifest, Path::FromUtf8("C:/lib/collect.py"));
		ASSERT_TRUE(parsed);
		ASSERT_TRUE(parsed->has_value());
		const ScriptManifest &manifest = **parsed;
		EXPECT_EQ(manifest.name, "Zbierz energie");
		EXPECT_EQ(manifest.category, "VASP");
		EXPECT_EQ(manifest.target, "folder");
		ASSERT_EQ(manifest.params.size(), 7u);
		EXPECT_EQ(manifest.params[0].label, "Plik");
		EXPECT_EQ(manifest.params[0].defaultValue, "OUTCAR");
		EXPECT_EQ(manifest.params[1].type, "int");
		EXPECT_DOUBLE_EQ(*manifest.params[1].max, 20.0);
		EXPECT_EQ(manifest.params[3].defaultValue, "false");
		EXPECT_EQ(manifest.params[4].choices, (std::vector<std::string>{"a", "b"}));
		EXPECT_EQ(manifest.params[5].label, "dir");
		EXPECT_EQ(manifest.outputs, std::vector<std::string>{"tsv"});
	}

	TEST(ScriptManifestIOTests, FileWithoutBlockIsNotALibraryScript)
	{
		const auto parsed = ScriptManifestIO::Parse("\"\"\"Just a docstring.\"\"\"\nprint(1)\n", Path::FromUtf8("a.py"));
		ASSERT_TRUE(parsed);
		EXPECT_FALSE(parsed->has_value());
		const auto noDocstring = ScriptManifestIO::Parse("print(1)\n", Path::FromUtf8("b.py"));
		ASSERT_TRUE(noDocstring);
		EXPECT_FALSE(noDocstring->has_value());
	}

	TEST(ScriptManifestIOTests, MalformedYamlReportsTheFileLine)
	{
		const char *text = "\"\"\"\n---\nname: x\nparams: [\n---\n\"\"\"\n";
		const auto parsed = ScriptManifestIO::Parse(text, Path::FromUtf8("bad.py"));
		ASSERT_FALSE(parsed);
		EXPECT_NE(parsed.Error().technicalDetails.find("line"), std::string::npos);
	}

	TEST(ScriptManifestIOTests, RejectsUnknownTypeAndChoiceWithoutChoices)
	{
		EXPECT_FALSE(ScriptManifestIO::Parse("\"\"\"\n---\nparams:\n  - {name: a, type: color}\n---\n\"\"\"", Path::FromUtf8("a.py")));
		EXPECT_FALSE(ScriptManifestIO::Parse("\"\"\"\n---\nparams:\n  - {name: a, type: choice}\n---\n\"\"\"", Path::FromUtf8("a.py")));
	}

	TEST(ScriptManifestIOTests, LaterLibraryOverridesEarlierByStem)
	{
		const std::filesystem::path root = std::filesystem::temp_directory_path() / "ds_script_library_test";
		std::filesystem::remove_all(root);
		std::filesystem::create_directories(root / "repo");
		std::filesystem::create_directories(root / "user");
		WriteFile(root / "repo" / "same.py", "\"\"\"\n---\nname: Repo\ncategory: B\n---\n\"\"\"\n");
		WriteFile(root / "repo" / "other.py", "\"\"\"\n---\nname: Other\ncategory: A\n---\n\"\"\"\n");
		WriteFile(root / "repo" / "_helper.py", "\"\"\"Helper, no manifest.\"\"\"\n");
		WriteFile(root / "user" / "same.py", "\"\"\"\n---\nname: User\ncategory: B\n---\n\"\"\"\n");

		const std::vector<ScriptManifest> scripts = ScriptManifestIO::ScanLibrary(
			{Path::FromResolved(root / "repo"), Path::FromResolved(root / "user"), Path::FromResolved(root / "missing")});
		ASSERT_EQ(scripts.size(), 2u);
		EXPECT_EQ(scripts[0].name, "Other"); // category A first
		EXPECT_EQ(scripts[1].name, "User");
		std::filesystem::remove_all(root);
	}

	TEST(ScriptManifestIOTests, EveryShippedLibraryScriptParses)
	{
		std::filesystem::path library = std::filesystem::current_path();
		while (!std::filesystem::is_directory(library / "scripts" / "library") && library != library.parent_path())
			library = library.parent_path();
		library /= std::filesystem::path("scripts") / "library";
		ASSERT_TRUE(std::filesystem::is_directory(library));

		std::vector<std::string> errors;
		const std::vector<ScriptManifest> scripts = ScriptManifestIO::ScanLibrary({Path::FromResolved(library)}, &errors);
		EXPECT_TRUE(errors.empty()) << errors.front();
		EXPECT_GE(scripts.size(), 8u);
		const bool hasServerParam = std::any_of(scripts.begin(), scripts.end(), [](const ScriptManifest &script) {
			return std::any_of(script.params.begin(), script.params.end(), [](const ScriptParam &p) { return p.type == "server"; });
		});
		EXPECT_TRUE(hasServerParam);
	}

	TEST(ScriptManifestTests, GeneratedChainIsALibraryScript)
	{
		const auto parsed = ScriptManifestIO::Parse(FullManifest, Path::FromUtf8("C:/lib/collect.py"));
		ASSERT_TRUE(parsed && parsed->has_value());
		ScriptChainStep first{**parsed, {{"depth", "2"}}, false};
		ScriptChainStep second{**parsed, {{"pattern", "path with \"quote\" \\ backslash"}}, true};
		const std::string code = GenerateChainScript("Mój łańcuch", "", {first, second});

		const auto chain = ScriptManifestIO::Parse(code, Path::FromUtf8("C:/lib/chain.py"));
		ASSERT_TRUE(chain) << chain.Error().technicalDetails;
		ASSERT_TRUE(chain->has_value());
		EXPECT_EQ((*chain)->name, "Mój łańcuch");
		EXPECT_EQ((*chain)->category, "Łańcuchy");
		EXPECT_EQ((*chain)->target, "folder");
		EXPECT_TRUE((*chain)->params.empty());
		EXPECT_NE((*chain)->description.find("Zbierz energie -> Zbierz energie"), std::string::npos);
		EXPECT_NE(code.find("\"target\": \"previous\""), std::string::npos);
		EXPECT_NE(code.find("\"--depth\", \"2\""), std::string::npos);
		EXPECT_NE(code.find("path with \\\"quote\\\" \\\\ backslash"), std::string::npos);
		std::ofstream(std::filesystem::temp_directory_path() / "ds_chain_test.py", std::ios::binary) << code;
	}

	TEST(ScriptManifestTests, BuildsArgumentsFromValuesAndDefaults)
	{
		const auto parsed = ScriptManifestIO::Parse(FullManifest, Path::FromUtf8("C:/lib/collect.py"));
		ASSERT_TRUE(parsed && parsed->has_value());
		const std::vector<std::string> arguments = BuildScriptArguments(
			**parsed, {{"depth", "7"}, {"strict", "true"}, {"dir", "C:/with space/x"}},
			Path::FromUtf8("C:/calc"), Path::FromUtf8("C:/out"));
		const std::vector<std::string> expected = {"--target", Path::FromUtf8("C:/calc").String(), "--out",
			Path::FromUtf8("C:/out").String(), "--pattern", "OUTCAR", "--depth", "7", "--sigma", "0.05", "--strict",
			"--mode", "a", "--dir", "C:/with space/x"};
		EXPECT_EQ(arguments, expected);

		ScriptManifest none = **parsed;
		none.target = "none";
		const std::vector<std::string> withoutTarget = BuildScriptArguments(none, {}, Path::FromUtf8("C:/calc"), Path::FromUtf8("C:/out"));
		EXPECT_EQ(withoutTarget[0], "--out");
		EXPECT_EQ(std::count(withoutTarget.begin(), withoutTarget.end(), "--strict"), 0);
	}
} // namespace DefectStudio::Tests
