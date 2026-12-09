#include <gtest/gtest.h>

#include "Domain/Scripts/PythonTraceback.hpp"

namespace DefectStudio::Tests
{
	TEST(PythonTracebackTests, RuntimeErrorGivesEveryFrameWithTheExceptionLine)
	{
		const char *stderrText = "Traceback (most recent call last):\r\n"
								 "  File \"C:\\lib\\run.py\", line 3, in <module>\r\n"
								 "    f()\r\n"
								 "    ~^^\r\n"
								 "  File \"C:\\lib\\run.py\", line 2, in f\r\n"
								 "    return y\r\n"
								 "NameError: name 'y' is not defined\r\n";
		const auto frames = ParsePythonTraceback(stderrText);
		ASSERT_EQ(frames.size(), 2u);
		EXPECT_EQ(frames[0].file, "C:\\lib\\run.py");
		EXPECT_EQ(frames[0].line, 3);
		EXPECT_EQ(frames[1].line, 2);
		EXPECT_EQ(frames[1].message, "NameError: name 'y' is not defined");
	}

	TEST(PythonTracebackTests, SyntaxErrorFromCompileHasNoInClause)
	{
		const char *stderrText = "Traceback (most recent call last):\n"
								 "  File \"D:\\app\\python_syntax_check.py\", line 8, in <module>\n"
								 "    compile(source.read(), path, \"exec\", dont_inherit=True)\n"
								 "  File \"C:/work/bad.py\", line 2\n"
								 "    if x\n"
								 "        ^\n"
								 "SyntaxError: expected ':'\n";
		const auto frames = ParsePythonTraceback(stderrText);
		ASSERT_EQ(frames.size(), 2u);
		EXPECT_EQ(frames[1].file, "C:/work/bad.py");
		EXPECT_EQ(frames[1].line, 2);
		EXPECT_EQ(frames[1].message, "SyntaxError: expected ':'");
	}

	TEST(PythonTracebackTests, NoTracebackGivesNoFrames)
	{
		EXPECT_TRUE(ParsePythonTraceback("").empty());
		EXPECT_TRUE(ParsePythonTraceback("warning: something\n").empty());
	}
} // namespace DefectStudio::Tests
