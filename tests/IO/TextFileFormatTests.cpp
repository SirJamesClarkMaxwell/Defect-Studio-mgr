#include <gtest/gtest.h>

#include "IO/TextFileIO.hpp"

namespace DefectStudio::Tests
{
	TEST(TextFileFormatTests, CrlfWithBomRoundTripsThroughLfText)
	{
		const std::string original = "\xEF\xBB\xBF" "ENCUT = 500\r\nISMEAR = 0\r\n";
		const TextFormat format = TextFileIO::DetectFormat(original);
		EXPECT_TRUE(format.utf8Bom);
		EXPECT_TRUE(format.crlf);
		EXPECT_EQ(TextFileIO::ApplyFormat("ENCUT = 500\nISMEAR = 0\n", format), original);
	}

	TEST(TextFileFormatTests, LfFileStaysLf)
	{
		const TextFormat format = TextFileIO::DetectFormat("a\nb\r\n");
		EXPECT_FALSE(format.utf8Bom);
		EXPECT_FALSE(format.crlf);
		EXPECT_EQ(TextFileIO::ApplyFormat("a\nb\n", format), "a\nb\n");
	}

	TEST(TextFileFormatTests, ExistingCrIsNotDoubled)
	{
		EXPECT_EQ(TextFileIO::ApplyFormat("a\r\nb\n", TextFormat{false, true}), "a\r\nb\r\n");
	}
} // namespace DefectStudio::Tests
