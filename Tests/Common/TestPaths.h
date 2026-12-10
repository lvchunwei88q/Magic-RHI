#pragma once

// Path helpers shared by the tests. Everything goes through std::filesystem, so the separator and
// the "where is the running binary" question are answered by the platform instead of by literal
// "\\" in the test bodies.

#include <filesystem>
#include <string>
#include <system_error>

#include <IO.h> // IO::AbsolutePath, FS access from Core

namespace TestPaths
{
    using path = std::filesystem::path;

    // Directory that holds the running test binary; Core already asks the OS for it.
    inline path ExecutableDirectory()
    {
        return IO::AbsolutePath::Get().GetEngineDirectory();
    }

    // Repository root: the nearest ancestor of the executable directory that contains "Tests".
    // Walking up beats counting "..\\..", which only holds for the current Binary/<config> layout.
    inline path RepositoryRoot()
    {
        const path ExeDirectory = ExecutableDirectory();

        path Candidate = ExeDirectory;
        for (int Depth = 0; Depth < 6 && !Candidate.empty(); ++Depth)
        {
            std::error_code Error;
            if (std::filesystem::is_directory(Candidate / "Tests", Error))
            {
                return Candidate;
            }
            Candidate = Candidate.parent_path();
        }

        // Keep the old layout as the fallback, so a moved binary still yields a readable path in the
        // error message instead of an empty string.
        return ExeDirectory / ".." / "..";
    }

    inline path TestDirectory(const std::string& TestName)
    {
        return RepositoryRoot() / "Tests" / TestName;
    }

    inline path ShaderDirectory(const std::string& TestName)
    {
        return TestDirectory(TestName) / "Shader";
    }

    // Compiler include paths are directories and must carry the separator themselves.
    inline std::string WithTrailingSeparator(const std::string& Directory)
    {
        std::string Result = Directory;
        if (!Result.empty() && Result.back() != path::preferred_separator)
        {
            Result.push_back(path::preferred_separator);
        }
        return Result;
    }

    // Join for the places that keep paths as plain strings (shader file reads, source descriptions).
    inline std::string Join(const std::string& Directory, const std::string& Name)
    {
        return (path(Directory) / Name).string();
    }
}