// Dialect translation rules (design section 14.4) and engine database plans.
import std;
import mcpplibs.mtest;
import nlohmann.json;
import mcppls.base.path;
import mcppls.spec.database;
import mcppls.spec.kit;
import mcppls.spec.metadata;
import mcppls.toolchain.probe;
import mcppls.project.scan;
import mcppls.project.infer;
import mcppls.project.detect;
import mcppls.project.model;
import mcppls.spec.options;
import mcppls.project.modelcache;
import mcppls.normalize.gnu;
import mcppls.normalize.msvc;
import mcppls.normalize.plan;
import mcppls.normalize.semantic;
import mcpplibs.os;

namespace base = mcppls::base;

namespace os = mcpplibs::os;

namespace s = mcppls::spec;
namespace n = mcppls::normalize;
namespace p = mcppls::project;
using mcppls::toolchain::ToolchainFacts;

namespace {

bool contains(const std::vector<std::string>& words, std::string_view word) {
    return std::ranges::find(words, word) != words.end();
}

bool contains_prefix(const std::vector<std::string>& words, std::string_view prefix) {
    return std::ranges::any_of(words, [&](const std::string& word) { return word.starts_with(prefix); });
}

ToolchainFacts gcc_facts(std::string target = "x86_64-linux-gnu") {
    ToolchainFacts facts;
    facts.toolchain.family = s::Family::gcc;
    facts.toolchain.version = "16.1.0";
    facts.toolchain.driver = "/opt/gcc/bin/g++";
    facts.toolchain.target = target;
    facts.toolchain.stdlib = s::Stdlib { "libstdc++", "16.1.0", "/opt/gcc/lib64/libstdc++.modules.json" };
    if (target.find("mingw") != std::string::npos) facts.mingwRoot = "/opt/mingw";
    else facts.gccInstallDirectory = "/opt/gcc/lib/gcc/x86_64-linux-gnu/16.1.0";
    return facts;
}

ToolchainFacts msvc_facts(s::Family family) {
    ToolchainFacts facts;
    facts.toolchain.family = family;
    facts.toolchain.version = family == s::Family::msvc ? "19.44.35228" : "20.1.8";
    facts.toolchain.driver = "C:/VS/VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64/cl.exe";
    facts.toolchain.target = "x86_64-pc-windows-msvc";
    facts.toolchain.stdlib = s::Stdlib { "msvc-stl", "14.44.35207", "C:/VS/VC/Tools/MSVC/14.44.35207/modules/modules.json" };
    facts.msvc = mcppls::toolchain::MsvcEnvironment { "C:/VS/VC/Tools/MSVC/14.44.35207", "14.44.35207", "C:/Windows Kits/10", "10.0.26100.0" };
    facts.msCompatibilityVersion = family == s::Family::msvc ? "19.44.35228" : "19.44";
    return facts;
}

// mcpp-community/mcpp#797: what mcpp 2026.10.11.1 describes for a package with a build.mcpp that imports mcpp's engine
// interface and a library of [build-dependencies], `gen`, and that has `both` in both tables. The build programs' sets see
// only each other. `hostToolchain` is theirs; `hostBoth` is the source of their instance of `both`.
s::Database build_program_database(std::string hostToolchain, std::string hostBoth = "/p/deps/both/both.cppm") {
    s::Database database;
    database.hasIde = true;
    const auto unit = [](std::string source, std::vector<std::string> arguments, std::string provides, std::vector<std::string> requires_) {
        s::TranslationUnit each;
        each.source = source;
        each.workDirectory = "/p";
        each.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules" };
        each.arguments.insert(each.arguments.end(), arguments.begin(), arguments.end());
        each.arguments.insert(each.arguments.end(), { "-c", source, "-o", source + ".o" });
        if (!provides.empty()) each.providedModules.emplace_back(provides, "");
        each.role = provides.empty() ? s::Role::non_module : s::Role::module_interface;
        each.requiredModules = std::move(requires_);
        return each;
    };
    const auto set = [&](std::string name, std::string configuration, std::string toolchain, std::vector<s::TranslationUnit> units) {
        s::Set each;
        each.name = std::move(name);
        each.hasIde = true;
        each.configuration = std::move(configuration);
        each.toolchain = std::move(toolchain);
        each.units = std::move(units);
        database.sets.push_back(std::move(each));
    };
    const std::string target { "gcc-16.1.0-x86_64-linux-gnu" };
    set("app", "dev", target, { unit("/p/src/main.cpp", { "-DTARGET" }, "", { "both" }) });
    set("mcpplibs.both", "dev", target, { unit("/p/deps/both/both.cppm", { "-DTARGET" }, "both", {}) });
    set("mcpplibs.gen:host", "build-program", hostToolchain, { unit("/p/deps/gen/gen.cppm", { "-DHOST" }, "gen", {}) });
    set("mcpplibs.both:host", "build-program", hostToolchain, { unit(hostBoth, { "-DHOST" }, "both", {}) });
    set("mcpp:core", "build-program", hostToolchain, { unit("/home/.mcpp/engine/1/modules/mcpp.cppm", { "-DHOST" }, "mcpp", {}) });
    set("app:build", "build-program", hostToolchain, { unit("/p/build.mcpp", { "-DHOST", "-x", "c++" }, "", { "mcpp", "gen", "both" }) });
    std::vector<std::string> targets { "app", "mcpplibs.both" };
    std::vector<std::string> programs { "mcpplibs.gen:host", "mcpplibs.both:host", "mcpp:core", "app:build" };
    for (auto& each : database.sets) {
        const auto& group = s::is_build_program_set(each) ? programs : targets;
        for (const auto& name : group) {
            if (name != each.name) each.visibleSets.push_back(name);
        }
    }
    return database;
}

} // namespace

using namespace mcpplibs::mtest;

UTest normalize_tests{"normalize", [] {

    "P1: GCC on Linux"_test = [] {
        const auto facts = gcc_facts();
        const std::vector<std::string> arguments { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", "-fmodule-mapper=/p/m.map", "-O0", "-g",
            "--sysroot=/opt/subos", "-B/opt/binutils/bin", "-fdeps-format=p1689r5", "-MD", "-MF", "x.d", "-c", "src/greet/greet.cppm", "-o", "obj/greet.o" };
        const auto out = n::translate_gnu(n::GnuInput { arguments, "/p/src/greet/greet.cppm", "/p", &facts, true });
        expect(contains(out, "-std=c++23") && contains(out, "-O0") && contains(out, "--sysroot=/opt/subos"));
        expect(!contains(out, "-fmodules") && !contains_prefix(out, "-fmodule-mapper") && !contains_prefix(out, "-B") && !contains_prefix(out, "-fdeps"));
        expect(std::ranges::count(out, std::string { "-c" }) == 1) << "the build's -c is replaced by the engine's own, once: " << std::format("{}", out);
        expect(!contains(out, "-o") && !contains(out, "obj/greet.o") && !contains(out, "src/greet/greet.cppm"));
        expect(!contains(out, "-MD") && !contains(out, "-MF") && !contains(out, "x.d"));
        expect(contains(out, "--no-default-config") && contains(out, "--target=x86_64-linux-gnu") && contains(out, "-stdlib=libstdc++"));
        expect(contains(out, "--gcc-install-dir=/opt/gcc/lib/gcc/x86_64-linux-gnu/16.1.0"));
        expect(out.size() >= 2 && out[out.size() - 2] == "-x" && out.back() == "c++-module");
    };

    "P2: GCC for MinGW uses the sysroot"_test = [] {
        const auto facts = gcc_facts("x86_64-w64-mingw32");
        const std::vector<std::string> arguments { "/opt/mingw/bin/x86_64-w64-mingw32-g++", "-std=c++23", "-c", "/p/main.cpp" };
        const auto out = n::translate_gnu(n::GnuInput { arguments, "/p/main.cpp", "/p", &facts, false });
        expect(contains(out, "--sysroot=/opt/mingw"));
        expect(!contains_prefix(out, "--gcc-install-dir"));
        expect(!contains(out, "c++-module"));
    };

    "X-3: a command with no standard is read with the one GCC builds it with, where Clang's differs"_test = [] {
        expect(n::gcc_default_standard("16.1.0", false) == std::optional<std::string_view> { "gnu++20" });
        expect(n::gcc_default_standard("15.2.0", false) == std::nullopt) << "gnu++17 is Clang's default too";
        expect(n::gcc_default_standard("11", false) == std::nullopt);
        expect(n::gcc_default_standard("10.5.0", false) == std::optional<std::string_view> { "gnu++14" });
        expect(n::gcc_default_standard("15.1.0", true) == std::optional<std::string_view> { "gnu23" });
        expect(n::gcc_default_standard("13.3.0", true) == std::nullopt) << "gnu17 is Clang's default too";
        expect(n::gcc_default_standard("", false) == std::nullopt && n::gcc_default_standard("unknown", false) == std::nullopt);

        auto facts = gcc_facts();
        facts.toolchain.version = "16.1.0";
        const std::vector<std::string> bare { "/opt/gcc/bin/g++", "-O3", "-c", "/p/src/main.cpp" };
        auto out = n::translate_gnu(n::GnuInput { bare, "/p/src/main.cpp", "/p", &facts, false });
        expect(std::ranges::count(out, std::string { "-std=gnu++20" }) == 1) << std::format("{}", out);
        const std::vector<std::string> stated { "/opt/gcc/bin/g++", "-std=c++23", "-c", "/p/src/main.cpp" };
        out = n::translate_gnu(n::GnuInput { stated, "/p/src/main.cpp", "/p", &facts, false });
        expect(contains(out, "-std=c++23") && !contains(out, "-std=gnu++20")) << "a stated standard is the build's";
        const std::vector<std::string> cUnit { "/opt/gcc/bin/gcc", "-c", "/p/src/x.c" };
        out = n::translate_gnu(n::GnuInput { cUnit, "/p/src/x.c", "/p", &facts, false, true, true });
        expect(contains(out, "-std=gnu23") && !contains(out, "-std=gnu++20")) << std::format("{}", out);
        facts.toolchain.version = "14.2.0";
        out = n::translate_gnu(n::GnuInput { bare, "/p/src/main.cpp", "/p", &facts, false });
        expect(!contains_prefix(out, "-std=")) << "GCC 14 and Clang agree: nothing is added, and the command stays as 0.0.7 wrote it";
    };

    "P3: Clang strips BMI arguments and keeps the rest"_test = [] {
        ToolchainFacts facts;
        facts.toolchain.family = s::Family::clang;
        facts.toolchain.driver = "/llvm/bin/clang++";
        const std::vector<std::string> arguments { "/llvm/bin/clang++", "-std=c++23", "-stdlib=libc++", "-fmodule-file=a=/b/a.pcm",
            "-fmodule-output=/b/m.pcm", "-fprebuilt-module-path=/b", "-fmodules-reduced-bmi", "@CMakeFiles/m.dir/m.cppm.o.modmap",
            "-x", "c++-module", "--precompile", "-DX=1", "-I/p/include", "-c", "/p/m.cppm", "-o", "m.o" };
        const auto out = n::translate_gnu(n::GnuInput { arguments, "/p/m.cppm", "/p/build", &facts, true });
        expect(contains(out, "-stdlib=libc++") && contains(out, "-DX=1") && contains(out, "-I/p/include"));
        expect(!contains_prefix(out, "-fmodule-file") && !contains_prefix(out, "-fmodule-output") && !contains_prefix(out, "-fprebuilt"));
        expect(!contains(out, "-fmodules-reduced-bmi") && !contains(out, "--precompile") && !contains_prefix(out, "@"));
        expect(std::ranges::count(out, std::string { "c++-module" }) == 1);
        expect(!contains(out, "--no-default-config"));
    };

    "P7: a CMake cl.exe command becomes a clang++ command"_test = [] {
        const auto facts = msvc_facts(s::Family::msvc);
        // CMake's module map expanded: -interface, -ifcOutput and -reference with the dash spelling.
        const std::vector<std::string> arguments { "C:\\PROGRA~1\\MICROS~2\\2022\\ENTERP~1\\VC\\Tools\\MSVC\\1444~1.352\\bin\\Hostx64\\x64\\cl.exe",
            "/nologo", "/TP", "/DWIN32", "/D_WINDOWS", "/EHsc", "/Ob0", "/Od", "/RTC1", "-std:c++latest", "-MDd", "-Zi", "/showIncludes",
            "-interface", "-ifcOutput", "CMakeFiles\\greet.dir\\greet.ifc", "-reference", "std=CMakeFiles\\__cmake_cxx23.dir\\std.ifc",
            "/FoCMakeFiles\\greet.dir\\src\\greet.ixx.obj", "/FdCMakeFiles\\greet.dir\\greet.pdb", "/FS", "-c", "C:\\p\\src\\greet.ixx" };
        const auto out = n::translate_msvc(n::MsvcInput { arguments, "C:/p/src/greet.ixx", "C:/p/build", &facts, true });
        expect(contains(out, "-DWIN32") && contains(out, "-D_WINDOWS") && contains(out, "-std=c++26")) << std::format("{}", out);
        expect(contains(out, "-fcxx-exceptions") && contains(out, "-fexceptions") && contains(out, "-fms-runtime-lib=dll_dbg"));
        expect(!contains_prefix(out, "/") && !contains_prefix(out, "-interface") && !contains_prefix(out, "-ifc") && !contains_prefix(out, "-reference"))
            << std::format("{}", out);
        expect(!contains(out, "std=CMakeFiles\\__cmake_cxx23.dir\\std.ifc") && !contains(out, "CMakeFiles\\greet.dir\\greet.ifc"));
        expect(!contains(out, "C:\\p\\src\\greet.ixx") && std::ranges::count(out, std::string { "-c" }) == 1 && !contains_prefix(out, "-Zi"));
        expect(contains(out, "--no-default-config") && contains(out, "--target=x86_64-pc-windows-msvc"));
        expect(contains(out, "-fms-compatibility-version=19.44.35228"));
        expect(contains(out, "-Xmicrosoft-visualc-tools-root") && contains(out, "C:/VS/VC/Tools/MSVC/14.44.35207"));
        expect(contains(out, "-Xmicrosoft-windows-sdk-root") && contains(out, "-Xmicrosoft-windows-sdk-version") && contains(out, "10.0.26100.0"));
        expect(contains(out, "-fno-aligned-allocation"));
        // Issue #97: beside it, the macro that keeps vcruntime_new.h's std::align_val_t and aligned operator new.
        expect(contains(out, "-D__cpp_aligned_new=201606L"));
        expect(out.size() >= 2 && out[out.size() - 2] == "-x" && out.back() == "c++-module");
        // Without the workaround (the maintained engine), neither.
        const auto plain = n::translate_msvc(n::MsvcInput { arguments, "C:/p/src/greet.ixx", "C:/p/build", &facts, true, false });
        expect(!contains(plain, "-fno-aligned-allocation") && !contains_prefix(plain, "-D__cpp_aligned_new")) << std::format("{}", plain);
    };

    "P7: an mcpp cl.exe command"_test = [] {
        const auto facts = msvc_facts(s::Family::msvc);
        const std::vector<std::string> arguments { "C:\\VS\\VC\\Tools\\MSVC\\14.44.35207\\bin\\Hostx64\\x64\\cl.exe", "/std:c++latest", "/nologo",
            "/EHsc", "/utf-8", "/MD", "/reference", "std=D:\\w\\target\\ifc.cache\\std.ifc", "/ifcSearchDir", "D:\\w\\target\\ifc.cache",
            "/Od", "/Zi", "/FS", "-c", "D:\\w\\src\\main.cpp", "-o", "D:\\w\\target\\obj\\main.obj" };
        const auto out = n::translate_msvc(n::MsvcInput { arguments, "D:/w/src/main.cpp", "D:/w", &facts, false });
        expect(contains(out, "-std=c++26") && contains(out, "-fms-runtime-lib=dll")) << std::format("{}", out);
        expect(!contains(out, "D:\\w\\target\\ifc.cache") && !contains(out, "D:\\w\\target\\obj\\main.obj") && !contains(out, "-o"));
        expect(!contains(out, "c++-module"));
    };

    "P7: mcpp system include directories retain their order and classification"_test = [] {
        const std::vector<std::string> arguments { "cl.exe", "/Ilocal", "-isystemD:/deps/first include", "-isystem",
            "D:/deps/second", "/external:ID:/deps/third", "/std:c++20", "-c", "D:/p/main.cpp" };
        const auto out = n::translate_msvc(n::MsvcInput { arguments, "D:/p/main.cpp", "D:/p" });
        const std::vector<std::string> search { "-Ilocal", "-isystem", "D:/deps/first include", "-isystem", "D:/deps/second",
            "-isystem", "D:/deps/third", "-std=c++20" };
        expect(!std::ranges::search(out, search).empty()) << std::format("{}", out);
    };

    "P6: clang-cl passes GNU arguments through"_test = [] {
        const auto facts = msvc_facts(s::Family::clang_cl);
        const std::vector<std::string> arguments { "C:/LLVM/bin/clang-cl.exe", "/std:c++20", "/GR-", "/I", "C:/p/include", "/FIpch.h",
            "/external:I", "C:/deps", "/clang:-fmodule-output=C:/b/m.pcm", "/clang:-fmodule-file=std=C:/b/std.pcm", "-fmodule-file=a=C:/b/a.pcm",
            "-Wno-unused", "-mavx2", "/Zc:alignedNew-", "/c", "C:/p/src/m.ixx" };
        const auto out = n::translate_msvc(n::MsvcInput { arguments, "C:/p/src/m.ixx", "C:/p", &facts, true });
        expect(contains(out, "-std=c++20") && contains(out, "-fno-rtti") && contains(out, "-IC:/p/include")) << std::format("{}", out);
        expect(contains(out, "-include") && contains(out, "pch.h") && contains(out, "-isystem") && contains(out, "C:/deps"));
        expect(contains(out, "-Wno-unused") && contains(out, "-mavx2") && contains(out, "-fms-runtime-lib=static"));
        expect(!contains_prefix(out, "-fmodule-output") && !contains_prefix(out, "-fmodule-file"));
        expect(std::ranges::count(out, std::string { "-fno-aligned-allocation" }) == 1);
        expect(!contains_prefix(out, "-D__cpp_aligned_new")) << "the build turned aligned new off itself (/Zc:alignedNew-)";
        expect(contains(out, "-fms-compatibility-version=19.44"));
    };

    "P5: clang++ for the MSVC ABI"_test = [] {
        auto facts = msvc_facts(s::Family::clang);
        facts.toolchain.driver = "C:/LLVM/bin/clang++.exe";
        const std::vector<std::string> arguments { "C:/LLVM/bin/clang++.exe", "-std=c++23", "-fmodule-file=std=D:/w/pcm.cache/std.pcm",
            "-fprebuilt-module-path=D:/w/pcm.cache", "-O0", "-g", "-c", "D:/w/src/greet.cppm", "-o", "D:/w/obj/greet.m.o" };
        const auto out = n::translate_gnu(n::GnuInput { arguments, "D:/w/src/greet.cppm", "D:/w", &facts, true });
        expect(contains(out, "--target=x86_64-pc-windows-msvc") && contains(out, "-Xmicrosoft-visualc-tools-root")) << std::format("{}", out);
        expect(contains(out, "-fno-aligned-allocation") && !contains_prefix(out, "-fmodule-file") && !contains_prefix(out, "-fprebuilt"));
        expect(out.back() == "c++-module");
    };

    "kit arguments and semantic subsets"_test = [] {
        s::Kit kit;
        kit.target = "x86_64-w64-mingw32";
        kit.arguments = { "-nostdinc++", "-nostdlibinc" };
        kit.systemIncludeDirectories = { "/kit/include/c++/v1", "/kit/include" };
        const auto out = n::kit_arguments(kit, "c++26", "");
        const std::vector<std::string> expected { "--no-default-config", "--target=x86_64-w64-mingw32", "-std=c++26", "-nostdinc++",
                                                  "-nostdlibinc", "-isystem", "/kit/include/c++/v1", "-isystem", "/kit/include", "-c" };
        expect(out == expected) << std::format("{}", out);
        const std::vector<std::string> command { "cl.exe", "/IC:/inc", "/DA=1", "/std:c++20", "-O2", "/FIpch.h", "-I", "x" };
        const auto subset = n::semantic_subset(command);
        const std::vector<std::string> wanted { "-IC:/inc", "-DA=1", "-std=c++20", "-includepch.h", "-I", "x" };
        expect(subset == wanted) << std::format("{}", subset);
        expect(n::language_standard_of(command) == "c++20");
    };

    // Fix plan F1 (issue #23): a windows-msvc command with -flto and without -c makes the driver plan a link, and
    // its `LTO requires -fuse-ld=lld` fails clangd's module scan, so no module is built. Every engine command
    // carries exactly one -c, and the link arguments stay: the project's LTO is not the engine's business.
    // mcpp-community/mcpp#797: build.mcpp is C++ because mcpp's command says `-x c++`; the translations drop the build's
    // spelling of the language, and the plan states it again for a source whose name does not tell the Clang driver.
    "a build program is read as C++ whatever its name"_test = [] {
        expect(p::clang_names_language("/p/src/main.cpp") && p::clang_names_language("/p/src/m.cppm") && p::clang_names_language("/p/a.C"));
        expect(p::clang_names_language("/p/a.c") && p::clang_names_language("/p/include/a.h") && p::clang_names_language("/p/a.hpp"));
        expect(!p::clang_names_language("/p/build.mcpp") && !p::clang_names_language("/p/m.ixx") && !p::clang_names_language("/p/a.inl"));
        expect(p::is_build_program_source("/p/build.mcpp") && !p::is_build_program_source("/p/build.cpp"));
        const auto database = build_program_database("gcc-16.1.0-x86_64-linux-gnu");
        std::map<std::string, ToolchainFacts, std::less<>> facts { { "gcc-16.1.0-x86_64-linux-gnu", gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [](std::string_view) { return p::ScanResult {}; };
        const auto plan = n::plan_engine(input);
        const auto entry = std::ranges::find(plan.entries, std::string { "/p/build.mcpp" }, &n::EngineEntry::file);
        expect(fatal(entry != plan.entries.end()));
        const auto& arguments = entry->arguments;
        expect(arguments.size() > 3 && arguments[arguments.size() - 3] == "-x" && arguments[arguments.size() - 2] == "c++" && arguments.back() == "/p/build.mcpp")
            << std::format("{}", arguments);
        const auto main = std::ranges::find(plan.entries, std::string { "/p/src/main.cpp" }, &n::EngineEntry::file);
        expect(fatal(main != plan.entries.end()));
        expect(!contains(main->arguments, "-x")) << std::format("{}", main->arguments);
    };

    // The default context reads both configurations when they share a toolchain: a unit both compile is read as the
    // targets build it, and a build program's own version of a module the targets provide is read in its own context.
    "the default context reads the targets first, and the build programs beside them"_test = [] {
        std::map<std::string, ToolchainFacts, std::less<>> facts { { "gcc-16.1.0-x86_64-linux-gnu", gcc_facts() },
                                                                    { "gcc-16.1.0-host", gcc_facts() } };
        n::PlanInput input;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [](std::string_view) { return p::ScanResult {}; };
        const auto entry_of = [](const n::EnginePlan& plan, std::string_view file) {
            return std::ranges::find(plan.entries, std::string { file }, &n::EngineEntry::file);
        };

        const auto shared = build_program_database("gcc-16.1.0-x86_64-linux-gnu");
        input.database = &shared;
        const auto one = n::plan_engine(input);
        const auto both = entry_of(one, "/p/deps/both/both.cppm");
        expect(fatal(both != one.entries.end()));
        expect(contains(both->arguments, "-DTARGET") && !contains(both->arguments, "-DHOST")) << std::format("{}", both->arguments);
        expect(entry_of(one, "/p/build.mcpp") != one.entries.end() && entry_of(one, "/home/.mcpp/engine/1/modules/mcpp.cppm") != one.entries.end());
        expect(one.issues.empty() && one.otherContextSources.empty()) << one.issues.size() << " issues";

        const auto versions = build_program_database("gcc-16.1.0-x86_64-linux-gnu", "/p/deps/both2/both.cppm");
        input.database = &versions;
        const auto two = n::plan_engine(input);
        expect(entry_of(two, "/p/deps/both2/both.cppm") == two.entries.end());
        expect(std::ranges::none_of(two.issues, [](const n::PlanIssue& issue) { return issue.code == "ambiguous-module"; }));
        expect(two.otherContextSources == std::vector<std::pair<std::string, std::string>> { { "/p/deps/both2/both.cppm", "mcpplibs.both:host" } })
            << std::format("{}", two.otherContextSources);

        // A cross build: the build programs are compiled for the build machine and read in their own context.
        const auto cross = build_program_database("gcc-16.1.0-host");
        input.database = &cross;
        const auto targets = n::plan_engine(input);
        expect(entry_of(targets, "/p/build.mcpp") == targets.entries.end() && entry_of(targets, "/p/src/main.cpp") != targets.entries.end());
        expect(std::ranges::find(targets.otherContextSources, std::pair<std::string, std::string> { "/p/build.mcpp", "app:build" })
               != targets.otherContextSources.end()) << std::format("{}", targets.otherContextSources);
        input.contextSet = "app:build";
        const auto programs = n::plan_engine(input);
        expect(entry_of(programs, "/p/build.mcpp") != programs.entries.end() && entry_of(programs, "/p/src/main.cpp") == programs.entries.end());
        const auto host = entry_of(programs, "/p/deps/both/both.cppm");
        expect(fatal(host != programs.entries.end()));
        expect(contains(host->arguments, "-DHOST")) << std::format("{}", host->arguments);
        expect(programs.otherContextSources.empty()) << std::format("{}", programs.otherContextSources);
    };

    "every engine command stops before linking, and keeps -flto"_test = [] {
        const auto once = [](const std::vector<std::string>& out) { return std::ranges::count(out, std::string { "-c" }) == 1; };
        auto clangxx = msvc_facts(s::Family::clang);
        clangxx.toolchain.driver = "C:/LLVM/bin/clang++.exe";
        const std::vector<std::string> gnu { "C:/LLVM/bin/clang++.exe", "--target=x86_64-pc-windows-msvc", "-std=c++23", "-flto", "-O2",
                                             "-c", "-c", "D:/w/src/m.cppm", "-o", "D:/w/obj/m.obj" };
        for (const bool importable : { true, false }) {
            const auto out = n::translate_gnu(n::GnuInput { gnu, "D:/w/src/m.cppm", "D:/w", &clangxx, importable });
            expect(once(out) && contains(out, "-flto") && contains(out, "--target=x86_64-pc-windows-msvc")) << std::format("{}", out);
            expect(importable ? out.back() == "c++-module" : !contains(out, "c++-module")) << std::format("{}", out);
        }
        const auto clangCl = msvc_facts(s::Family::clang_cl);
        const std::vector<std::string> cl { "C:/LLVM/bin/clang-cl.exe", "/std:c++latest", "-flto", "/GL", "/MD", "/c", "-c", "C:/p/src/m.ixx",
                                            "/FoC:/p/obj/m.obj" };
        const auto fromCl = n::translate_msvc(n::MsvcInput { cl, "C:/p/src/m.ixx", "C:/p", &clangCl, true });
        expect(once(fromCl) && contains(fromCl, "-flto") && !contains(fromCl, "/c") && !contains_prefix(fromCl, "/")) << std::format("{}", fromCl);
        const auto cmsvc = msvc_facts(s::Family::msvc);
        const std::vector<std::string> msvc { "cl.exe", "/std:c++latest", "/GL", "/c", "C:/p/src/main.cpp" };
        expect(once(n::translate_msvc(n::MsvcInput { msvc, "C:/p/src/main.cpp", "C:/p", &cmsvc, false })));
        s::Kit kit;
        kit.target = "x86_64-pc-windows-msvc";
        expect(once(n::kit_arguments(kit, "c++23", "")));

        // The plan: project units, a file the editor opened outside the model, a stand-in, prime units and std all
        // come from these arguments, and each carries the one -c.
        const std::map<std::string, std::string> sources {
            { "/w/src/main.cpp", "import std;\nimport app.core;\nimport missing.module;\nint main() {}\n" },
            { "/w/src/core.cppm", "export module app.core;\nimport std;\n" },
            { "/w/apps/tool.cpp", "import app.core;\nint tool() { return 0; }\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "app";
        set.hasIde = true;
        set.toolchain = "llvm-22.1.8-x86_64-pc-windows-msvc";
        for (const std::string path : { "/w/src/main.cpp", "/w/src/core.cppm" }) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/w";
            unit.arguments = { "clang++", "--target=x86_64-pc-windows-msvc", "-std=c++23", "-flto", "-c", path, "-o", path + ".obj" };
            set.units.push_back(std::move(unit));
        }
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { set.toolchain, clangxx } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.primeDirectory = "/cache/prime";
        input.stubDirectory = "/cache/stubs";
        input.openSources = { "/w/apps/tool.cpp" };
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.metadataReader = [](std::string_view) {
            return std::vector<s::ModuleEntry> { { "std", "C:/VS/VC/Tools/MSVC/14.44.35207/modules/std.ixx", true, {}, {} } };
        };
        const auto plan = n::plan_engine(input);
        std::set<std::string> kinds;
        for (const auto& entry : plan.entries) {
            expect(once(entry.arguments) && contains(entry.arguments, "-flto")) << entry.file << ": " << std::format("{}", entry.arguments);
            if (entry.file.starts_with("/cache/prime/")) kinds.insert("prime");
            else if (entry.file.starts_with("/cache/stubs/")) kinds.insert("stand-in");
            else if (entry.file.ends_with("std.ixx")) kinds.insert("std");
            else if (entry.file == "/w/apps/tool.cpp") kinds.insert("opened");
            else kinds.insert("unit");
        }
        expect(kinds == std::set<std::string> { "opened", "prime", "stand-in", "std", "unit" }) << std::format("{}", kinds);
    };

    "a C++ standard is read the way every spelling names it"_test = [] {
        expect(n::cxx_standard("c++26") == std::optional<std::pair<int, bool>> { std::pair { 2026, false } });
        expect(n::cxx_standard("gnu++2c") == std::optional<std::pair<int, bool>> { std::pair { 2026, true } });
        expect(n::cxx_standard("c++latest") == std::optional<std::pair<int, bool>> { std::pair { 2026, false } });
        expect(n::cxx_standard("c++2b")->first == 2023 && n::cxx_standard("c++1z")->first == 2017 && n::cxx_standard("c++20")->first == 2020);
        expect(!n::cxx_standard("c17") && !n::cxx_standard("gnu11") && !n::cxx_standard("c++99") && !n::cxx_standard(""));
    };

    "the module units of a context are read with one standard, the newest they name (C++26 alignment)"_test = [] {
        // app.cpp at C++26 imports std and core; core.cppm at C++23: std built as either one cannot serve both.
        const std::map<std::string, std::string> sources {
            { "/p/src/app.cpp", "import std;\nimport core;\nint main() {}\n" },
            { "/p/src/core.cppm", "export module core;\nimport std;\n" },
            { "/p/src/old.cpp", "int old() { return 0; }\n" },
            { "/p/src/plain.c", "int c(void) { return 0; }\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "app";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        const std::map<std::string, std::string> standards { { "/p/src/app.cpp", "-std=c++26" }, { "/p/src/core.cppm", "-std=c++23" },
                                                             { "/p/src/old.cpp", "-std=c++17" }, { "/p/src/plain.c", "-std=c17" } };
        for (const auto& [path, standard] : standards) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/p";
            unit.arguments = { path.ends_with(".c") ? "/opt/gcc/bin/gcc" : "/opt/gcc/bin/g++", standard, "-c", path };
            set.units.push_back(std::move(unit));
        }
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { set.toolchain, gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.metadataReader = [](std::string_view) {
            return std::vector<s::ModuleEntry> { { "std", "/opt/gcc/include/c++/16/bits/std.cc", true, {}, {} } };
        };
        const auto plan = n::plan_engine(input);
        expect(plan.languageStandard == "c++26") << plan.languageStandard;
        expect(plan.standardsSeen == std::vector<std::string> { "c++23", "c++26" }) << std::format("{}", plan.standardsSeen);
        expect(plan.standardsRaised >= 1u);
        for (const auto& entry : plan.entries) {
            const auto standard = std::ranges::find_if(entry.arguments, [](const std::string& argument) { return argument.starts_with("-std="); });
            expect(fatal(standard != entry.arguments.end())) << entry.file;
            if (entry.file == "/p/src/old.cpp") expect(*standard == "-std=c++17") << "a unit with no module keeps its own";
            else if (entry.file == "/p/src/plain.c") expect(*standard == "-std=c17") << "a C unit keeps its own";
            else expect(*standard == "-std=c++26") << entry.file << ": " << *standard << " -- std, core and app share one";
        }
    };

    "module units whose build names no standard are read as C++23, other units as their compiler does (X-3)"_test = [] {
        // An xmake project without set_languages, built by GCC 16: no command names a standard.
        const std::map<std::string, std::string> sources {
            { "/p/src/app.cpp", "import std;\nimport core;\nint main() {}\n" },
            { "/p/src/core.cppm", "export module core;\nimport std;\n" },
            { "/p/src/old.cpp", "int old() { return 0; }\n" },
            { "/p/src/plain.c", "int c(void) { return 0; }\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "app";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        for (const auto& [path, text] : sources) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/p";
            unit.arguments = { path.ends_with(".c") ? "/opt/gcc/bin/gcc" : "/opt/gcc/bin/g++", "-O2", "-c", path };
            set.units.push_back(std::move(unit));
        }
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { set.toolchain, gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.metadataReader = [](std::string_view) {
            return std::vector<s::ModuleEntry> { { "std", "/opt/gcc/include/c++/16/bits/std.cc", true, {}, {} } };
        };
        const auto plan = n::plan_engine(input);
        expect(plan.standardAssumed && plan.languageStandard == "gnu++23") << plan.languageStandard;
        expect(plan.standardsRaised == 0u && plan.standardsSeen.empty());
        std::size_t modular { 0 };
        for (const auto& entry : plan.entries) {
            const auto count = std::ranges::count_if(entry.arguments, [](const std::string& argument) { return argument.starts_with("-std="); });
            expect(count == 1) << entry.file << ": one standard, " << count;
            const auto standard = std::ranges::find_if(entry.arguments, [](const std::string& argument) { return argument.starts_with("-std="); });
            if (standard == entry.arguments.end()) continue;
            if (entry.file == "/p/src/old.cpp") expect(*standard == "-std=gnu++20") << "a unit with no module is read as GCC 16 builds it";
            else if (entry.file == "/p/src/plain.c") expect(*standard == "-std=gnu23") << "a C unit as GCC 16 builds it";
            else {
                expect(*standard == "-std=gnu++23") << entry.file << ": " << *standard;
                ++modular;
            }
        }
        expect(modular == 3u) << "app, core and std";
    };

    "a plan resolves, injects std once and leaves out what cannot resolve"_test = [] {
        std::error_code ignored;
        const std::string root { mcppls::base::join_path(base::spelled(os::dirs::temp()),
            std::format("mcppls-test-plan-{}", std::chrono::steady_clock::now().time_since_epoch().count())) };
        (void)std::filesystem::create_directories(root, ignored);
        const std::map<std::string, std::string> sources {
            { "/p/src/main.cpp", "import std;\nimport hello.greet;\nimport missing.module;\nint main() {}\n" },
            { "/p/src/app.cpp", "import std;\nimport hello.greet;\nint run() { return 0; }\n" },
            { "/p/src/greet.cppm", "export module hello.greet;\nexport import :detail;\nimport std;\n" },
            { "/p/src/detail.cppm", "export module hello.greet:detail;\nimport std;\n" },
            { "/p/src/broken.cppm", "export module broken;\nimport nowhere;\n" },
            { "/p/src/user.cppm", "export module user;\nimport broken;\n" },
            { "/p/src/dup1.cppm", "export module dup;\n" },
            { "/p/src/dup2.cppm", "export module dup;\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "hello";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        for (const auto& [path, text] : sources) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/p";
            unit.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", "-c", path };
            set.units.push_back(std::move(unit));
        }
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { set.toolchain, gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        int manifestReads { 0 };
        input.metadataReader = [&](std::string_view manifest) {
            ++manifestReads;
            expect(manifest == "/opt/gcc/lib64/libstdc++.modules.json");
            return std::vector<s::ModuleEntry> { { "std", "/opt/gcc/include/c++/16/bits/std.cc", true, {}, {} },
                                                 { "std.compat", "/opt/gcc/include/c++/16/bits/std.compat.cc", true, {}, {} } };
        };
        const auto plan = n::plan_engine(input);
        std::set<std::string> files;
        for (const auto& entry : plan.entries) files.insert(entry.file);
        expect(files.contains("/p/src/main.cpp")) << "a unit that provides no module stays whatever it imports: clangd answers it (experiment S10)";
        expect(files.contains("/p/src/app.cpp")) << "a non-module unit whose imports resolve is written";
        expect(files.contains("/p/src/greet.cppm") && files.contains("/p/src/detail.cppm"));
        expect(!files.contains("/p/src/broken.cppm")) << "an interface with an unresolvable import is left out";
        expect(!files.contains("/p/src/user.cppm")) << "and so is an interface importing it";
        expect(files.contains("/p/src/dup1.cppm") && !files.contains("/p/src/dup2.cppm"));
        expect(files.contains("/opt/gcc/include/c++/16/bits/std.cc") && files.contains("/opt/gcc/include/c++/16/bits/std.compat.cc"));
        expect(plan.stdUnits == 2u);
        const auto has_issue = [&](std::string_view code, std::string_view module) {
            return std::ranges::any_of(plan.issues, [&](const n::PlanIssue& issue) { return issue.code == code && issue.module == module; });
        };
        expect(has_issue("unresolved-module", "missing.module"));
        expect(has_issue("unresolved-module", "nowhere"));
        expect(has_issue("ambiguous-module", "dup"));
        for (const auto& entry : plan.entries) {
            if (entry.file == "/p/src/greet.cppm") {
                expect(entry.arguments.front() == "/payload/clangd/bin/clang++");
                expect(entry.arguments.back() == "/p/src/greet.cppm");
                expect(contains(entry.arguments, "c++-module"));
            }
            if (entry.file.ends_with("std.cc")) {
                expect(contains(entry.arguments, "-Wno-reserved-module-identifier") && contains(entry.arguments, "--gcc-install-dir=/opt/gcc/lib/gcc/x86_64-linux-gnu/16.1.0"));
            }
        }
        const auto written = n::write_engine_database(root, plan);
        expect(written.has_value());
        const auto text = os::fs::read(mcppls::base::join_path(root, "compile_commands.json"));
        expect(fatal(text.has_value()));
        expect(nlohmann::json::parse(*text).size() == plan.entries.size());
        std::filesystem::remove_all(root, ignored);
    };

    "a C library listed first decides neither how std nor how C sources are built"_test = [] {
        // The shape of a workspace whose dependencies include C libraries (xlings: compat.mbedtls is its first set).
        const std::map<std::string, std::string> sources {
            { "/deps/mbedtls/library/aes.c", "int aes(void) { return 0; }\n" },
            { "/p/src/main.cpp", "import std;\nimport app.core;\nint main() {}\n" },
            { "/p/src/core.cppm", "export module app.core;\nimport std;\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set library;
        library.name = "compat.mbedtls";
        library.hasIde = true;
        library.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        s::TranslationUnit c;
        c.source = "/deps/mbedtls/library/aes.c";
        c.workDirectory = "/deps/mbedtls";
        c.arguments = { "/opt/gcc/bin/gcc", "-I/deps/mbedtls/include", "-std=c11", "-O0", "-c", c.source };
        library.units.push_back(c);
        s::Set app;
        app.name = "app";
        app.hasIde = true;
        app.toolchain = library.toolchain;
        for (const std::string path : { "/p/src/core.cppm", "/p/src/main.cpp" }) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/p";
            unit.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", "-O0", "-c", path };
            app.units.push_back(std::move(unit));
        }
        database.sets = { library, app };
        std::map<std::string, ToolchainFacts, std::less<>> facts { { library.toolchain, gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.primeDirectory = "/cache/prime";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.metadataReader = [](std::string_view) {
            return std::vector<s::ModuleEntry> { { "std", "/opt/gcc/include/c++/16/bits/std.cc", true, {}, {} } };
        };
        const auto plan = n::plan_engine(input);
        const auto entry_of = [&](std::string_view file) -> const n::EngineEntry* {
            const auto it = std::ranges::find_if(plan.entries, [&](const n::EngineEntry& entry) { return entry.file == file; });
            return it == plan.entries.end() ? nullptr : &*it;
        };
        const auto* stdEntry = entry_of("/opt/gcc/include/c++/16/bits/std.cc");
        expect(fatal(stdEntry != nullptr));
        expect(contains(stdEntry->arguments, "-std=c++23") && !contains(stdEntry->arguments, "-std=c11") && !contains(stdEntry->arguments, "-I/deps/mbedtls/include"))
            << "std takes the arguments of a C++ unit that imports it: " << std::format("{}", stdEntry->arguments);
        const auto* aes = entry_of("/deps/mbedtls/library/aes.c");
        expect(fatal(aes != nullptr));
        expect(aes->arguments.front() == "/payload/clangd/bin/clang" && contains(aes->arguments, "-std=c11"))
            << "a C source is read as C: " << std::format("{}", aes->arguments);
        const auto* core = entry_of("/p/src/core.cppm");
        expect(fatal(core != nullptr));
        expect(core->arguments.front() == "/payload/clangd/bin/clang++");
        const auto prime = std::ranges::find_if(plan.entries, [](const n::EngineEntry& entry) { return entry.file.ends_with("-std.cpp"); });
        expect(fatal(prime != plan.entries.end()));
        expect(contains(prime->arguments, "-std=c++23") && !contains(prime->arguments, "-std=c11")) << std::format("{}", prime->arguments);
    };

    "a module nothing provides gets a stand-in, and every unit stays"_test = [] {
        // robustness design C2: with stand-ins every import resolves, so clangd never builds a module whose import it
        // cannot resolve (experiments S2, S6); only the names the missing module would declare are missing.
        const std::map<std::string, std::string> sources {
            { "/p/src/main.cpp", "import hello.greet;\nimport missing.module;\nint main() {}\n" },
            { "/p/src/greet.cppm", "export module hello.greet;\n" },
            { "/p/src/broken.cppm", "export module broken;\nimport nowhere;\n" },
            { "/p/src/user.cppm", "export module user;\nimport broken;\n" },
            { "/p/src/lost.cppm", "export module lost;\n" },
            { "/p/src/usedlost.cpp", "import lost;\nint f() { return 0; }\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "hello";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        for (const auto& [path, text] : sources) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/p";
            unit.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", "-c", path };
            set.units.push_back(std::move(unit));
        }
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { set.toolchain, gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.stubDirectory = "/cache/stubs";
        input.moduleHintDirectory = "/cache/hints";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        // clangd reported that it cannot find `lost` although the plan has its unit.
        input.unresolvedModules = { { "lost", "Don't get the module unit for module lost" } };
        const auto plan = n::plan_engine(input);
        std::map<std::string, const n::EngineEntry*> byFile;
        std::map<std::string, const n::EngineEntry*> byModule;
        for (const auto& entry : plan.entries) {
            byFile[entry.file] = &entry;
            if (!entry.provides.empty()) byModule[entry.provides] = &entry;
        }
        for (const std::string file : { "/p/src/main.cpp", "/p/src/greet.cppm", "/p/src/broken.cppm", "/p/src/user.cppm", "/p/src/usedlost.cpp" }) {
            expect(byFile.contains(file)) << file << " stays";
        }
        expect(!byFile.contains("/p/src/lost.cppm")) << "a unit clangd cannot find is no use to it";
        const std::vector<std::string> wanted { "lost", "missing.module", "nowhere" };
        auto stubs = plan.stubModules;
        std::ranges::sort(stubs);
        expect(stubs == wanted) << std::format("{}", stubs);
        for (const auto& name : wanted) {
            expect(fatal(byModule.contains(name)));
            const auto& entry = *byModule[name];
            expect(entry.file.starts_with("/cache/stubs/") && entry.file.ends_with(".cppm") && entry.imports.empty());
            expect(contains(entry.arguments, "c++-module") && contains(entry.arguments, "-std=c++23") && entry.arguments.back() == entry.file);
        }
        expect(std::ranges::any_of(plan.stubSources, [](const auto& source) { return source.second == "export module nowhere;\n"; }));
        expect(contains(byFile["/p/src/user.cppm"]->moduleHints, "-fmodule-file=nowhere=/cache/hints/nowhere.pcm")) << "the stand-in is named to clangd like any unit";
        expect(plan.excludedFiles == std::vector<std::string> { "/p/src/lost.cppm" }) << std::format("{}", plan.excludedFiles);
    };

    "an import still being typed gets no stand-in, and a name no module can have is never planned"_test = [] {
        // import-hang plan §5: typing `import hello.greet;` goes through `import hello` and `import hello.`; with autosave
        // each reached the plan, got a stand-in and rewrote the engine database. A unit that provides a module still gets
        // its stand-in at once: building it with an import it cannot resolve is what stalls clangd.
        const std::map<std::string, std::string> sources {
            { "/p/src/main.cpp", "import hello;\nint main() {}\n" },
            { "/p/src/greet.cppm", "export module hello.greet;\nimport half;\n" },
            { "/p/src/other.cpp", "import gone;\nint f() { return 0; }\n" },
            { "/p/src/mid.cppm", "export module mid;\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "hello";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        for (const auto& [path, text] : sources) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/p";
            unit.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", "-c", path };
            // What a build tool's scan of a file saved mid-edit reported: `hello.` is no module name.
            if (path == "/p/src/other.cpp") unit.requiredModules = { "gone", "hello.", ".x", "a..b", "a:b:c" };
            if (path == "/p/src/mid.cppm") unit.providedModules = { { "mid.", "" } };
            set.units.push_back(std::move(unit));
        }
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { set.toolchain, gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.stubDirectory = "/cache/stubs";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        // clangd said it cannot find `hello`, as it does for an import being typed.
        input.unresolvedModules = { { "hello", "Don't get the module unit for module hello" } };
        input.editingSources = { "/p/src/main.cpp", "/p/src/greet.cppm" };
        const auto editing = n::plan_engine(input);
        auto stubs = editing.stubModules;
        std::ranges::sort(stubs);
        expect(stubs == std::vector<std::string> { "gone", "half" }) << "only the provider's and the quiet file's: " << std::format("{}", stubs);
        expect(editing.standInsDeferred);
        expect(editing.excludedFiles.empty()) << std::format("{}", editing.excludedFiles);
        for (const auto& issue : editing.issues) {
            expect(issue.module != "hello." && issue.module != ".x" && issue.module != "a..b" && issue.module != "a:b:c") << issue.module;
            if (issue.code == "unresolved-module" || issue.code == "module-build-failed") expect(issue.category == "code") << issue.code;
        }
        expect(std::ranges::any_of(editing.issues, [](const n::PlanIssue& issue) { return issue.code == "module-build-failed" && issue.module == "hello"; }))
            << "the import is still reported";
        expect(std::ranges::none_of(editing.entries, [](const n::EngineEntry& entry) { return entry.provides == "mid."; }))
            << "a provided name no module can have is never planned either";

        input.editingSources.clear();
        const auto quiet = n::plan_engine(input);
        stubs = quiet.stubModules;
        std::ranges::sort(stubs);
        expect(stubs == std::vector<std::string> { "gone", "half", "hello" }) << "once quiet, every stand-in: " << std::format("{}", stubs);
        expect(!quiet.standInsDeferred);

        // WA-CLANGD-013 retired (an engine that reports an import nothing provides and keeps answering the file): a file
        // that provides no module keeps such an import, quiet or not, and a module unit's own stand-in waits while the
        // unit is edited, even once an autosave put the import on disk.
        input.importersStallUnresolved = false;
        input.editingSources = { "/p/src/main.cpp", "/p/src/greet.cppm" };
        input.editingDiskImports = { { "/p/src/greet.cppm", { "half" } } };
        const auto recovering = n::plan_engine(input);
        expect(recovering.stubModules.empty()) << std::format("{}", recovering.stubModules);
        expect(recovering.standInsDeferred);
        for (const auto* name : { "gone", "hello", "half" }) {
            expect(std::ranges::any_of(recovering.issues, [&](const n::PlanIssue& issue) { return issue.module == name; })) << "still reported: " << name;
        }
        input.editingSources.clear();
        const auto recoveredQuiet = n::plan_engine(input);
        expect(recoveredQuiet.stubModules == std::vector<std::string> { "half" }) << "only the module unit's: " << std::format("{}", recoveredQuiet.stubModules);
        expect(!recoveredQuiet.standInsDeferred);
        expect(recoveredQuiet.excludedFiles.empty()) << std::format("{}", recoveredQuiet.excludedFiles);
    };

    "a file the editor opened that no set describes joins with the nearest unit's arguments"_test = [] {
        // robustness design C2: clangd guessed the command of xlings' apps/gui/main.cpp, a target of a feature the build did not
        // enable, and without a stand-in for the module it imports that nothing provides, kept a core busy for good.
        const std::map<std::string, std::string> sources {
            { "/p/src/core/a.cppm", "export module core.a;\n" },
            { "/p/src/main.cpp", "import core.a;\nint main() {}\n" },
            { "/p/apps/tui/main.cpp", "import tui.view;\nint main() {}\n" },
            { "/p/apps/tui/view.cppm", "export module tui.view;\nimport core.a;\n" },
            { "/p/apps/gui/main.cpp", "import core.a;\nimport gui.window;\nint main() {}\n" },
            { "/p/apps/gui/panel.cppm", "export module gui.panel;\nimport core.a;\n" },
        };
        s::Database database;
        database.hasIde = true;
        for (const auto& [name, prefix, define] : { std::tuple { "core", "/p/src/", "-DCORE" }, std::tuple { "tui", "/p/apps/tui/", "-DTUI" } }) {
            s::Set set;
            set.name = name;
            set.hasIde = true;
            set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
            for (const auto& [path, text] : sources) {
                if (!path.starts_with(prefix)) continue;
                s::TranslationUnit unit;
                unit.source = path;
                unit.workDirectory = "/p";
                unit.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", define, "-c", path };
                set.units.push_back(std::move(unit));
            }
            database.sets.push_back(std::move(set));
        }
        std::map<std::string, ToolchainFacts, std::less<>> facts { { "gcc-16.1.0-x86_64-linux-gnu", gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.stubDirectory = "/cache/stubs";
        input.moduleHintDirectory = "/cache/hints";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.openSources = { "/p/apps/gui/main.cpp", "/p/apps/gui/panel.cppm", "/p/src/main.cpp" };
        const auto plan = n::plan_engine(input);
        std::map<std::string, std::vector<const n::EngineEntry*>> byFile;
        for (const auto& entry : plan.entries) byFile[entry.file].push_back(&entry);
        expect(plan.openSources == std::vector<std::string> { "/p/apps/gui/main.cpp", "/p/apps/gui/panel.cppm" }) << std::format("{}", plan.openSources);
        expect(byFile["/p/src/main.cpp"].size() == 1u) << "a unit of a set is not planned twice";
        expect(fatal(byFile["/p/apps/gui/main.cpp"].size() == 1u && byFile["/p/apps/gui/panel.cppm"].size() == 1u));
        const auto& main = *byFile["/p/apps/gui/main.cpp"].front();
        expect(contains(main.arguments, "-DTUI") && !contains(main.arguments, "-DCORE")) << "the nearest unit's arguments: " << std::format("{}", main.arguments);
        expect(!contains(main.arguments, "c++-module") && main.arguments.back() == "/p/apps/gui/main.cpp" && main.provides.empty());
        expect(contains(main.moduleHints, "-fmodule-file=core.a=/cache/hints/core.a.pcm") && contains(main.moduleHints, "-fmodule-file=gui.window=/cache/hints/gui.window.pcm"))
            << std::format("{}", main.moduleHints);
        const auto& panel = *byFile["/p/apps/gui/panel.cppm"].front();
        expect(panel.provides == "gui.panel" && contains(panel.arguments, "c++-module") && contains(panel.arguments, "-DTUI"));
        expect(plan.stubModules == std::vector<std::string> { "gui.window" }) << "the module nothing provides gets a stand-in: " << std::format("{}", plan.stubModules);
    };

    // real-project plan RP3.4: a file opened while browsing a workspace may belong to a different project
    // nested inside it (a conformance fixture, a vendored copy, an example with its own manifest).
    // Borrowing the nearest unit's arguments for it, as the test above does for a target the same
    // project's own build did not enable, would fold that other project's modules into this one's
    // plan instead -- exactly what showed up as spurious unresolved/ambiguous-module issues against
    // mcppls's own repository (conformance fixtures and the benchmark's tasks each have their own manifest).
    "an opened file inside a nested project's own manifest is not folded into this plan"_test = [] {
        std::error_code ignored;
        const std::string root { mcppls::base::join_path(base::spelled(os::dirs::temp()),
            std::format("mcppls-test-plan-boundary-{}", std::chrono::steady_clock::now().time_since_epoch().count())) };
        const std::string coreSource { mcppls::base::join_path(root, "src/core/a.cppm") };
        const std::string vendoredMain { mcppls::base::join_path(root, "vendor/fixture/src/main.cpp") };
        (void)std::filesystem::create_directories(mcppls::base::parent_path(coreSource), ignored);
        (void)std::filesystem::create_directories(mcppls::base::parent_path(vendoredMain), ignored);
        (void)os::fs::write(coreSource, "export module core.a;\n");
        (void)os::fs::write(vendoredMain, "import missing.from.the.fixture;\nint main() {}\n");
        // What marks "vendor/fixture" as its own project rather than more of this one's sources.
        (void)os::fs::write(mcppls::base::join_path(root, "vendor/fixture/mcpp.toml"), "[package]\nname = \"fixture\"\n");

        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "hello";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        s::TranslationUnit unit;
        unit.source = coreSource;
        unit.workDirectory = root;
        unit.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", "-c", coreSource };
        set.units.push_back(std::move(unit));
        database.sets.push_back(std::move(set));
        std::map<std::string, ToolchainFacts, std::less<>> facts { { "gcc-16.1.0-x86_64-linux-gnu", gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = p::file_scanner();
        input.openSources = { vendoredMain };
        const auto plan = n::plan_engine(input);
        expect(plan.openSources.empty()) << "the fixture's own file is left for its own project to serve" << std::format("{}", plan.openSources);
        expect(std::ranges::none_of(plan.entries, [&](const n::EngineEntry& entry) { return entry.file == vendoredMain; }));
        expect(plan.issues.empty()) << "no spurious unresolved-module for the fixture's own deliberately-missing import: "
                                    << std::format("{}", plan.issues.size());
        std::filesystem::remove_all(root, ignored);
    };

    "a module clangd could not find leaves out only the providers that import it"_test = [] {
        // robustness design C2: clangd deadlocks building a module whose imports it cannot resolve (experiments S2, S6),
        // and nothing else stops it answering, so the providers above that module go and every other unit stays.
        const std::map<std::string, std::string> sources {
            { "/p/src/base.cppm", "export module base;\n" },
            { "/p/src/mid.cppm", "export module mid;\nimport base;\n" },
            { "/p/src/top.cppm", "export module top;\nimport mid;\n" },
            { "/p/src/main.cpp", "import top;\nimport other;\nint main() {}\n" },
            { "/p/src/impl.cpp", "module mid;\nint helper() { return 1; }\n" },
            { "/p/src/other.cppm", "export module other;\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "app";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        for (const auto& [path, text] : sources) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/p";
            unit.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", "-c", path };
            set.units.push_back(std::move(unit));
        }
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { set.toolchain, gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.unresolvedModules = { { "base", "Don't get the module unit for module base" } };
        const auto plan = n::plan_engine(input);
        std::set<std::string> files;
        for (const auto& entry : plan.entries) files.insert(entry.file);
        expect(files.contains("/p/src/base.cppm")) << "the unit itself imports nothing";
        expect(!files.contains("/p/src/mid.cppm") && !files.contains("/p/src/top.cppm")) << "providers above it cannot be built";
        expect(files.contains("/p/src/main.cpp") && files.contains("/p/src/impl.cpp")) << "units that provide nothing stay";
        expect(files.contains("/p/src/other.cppm")) << "an unrelated module is untouched";
        expect(plan.excludedFiles.size() == 2u) << plan.excludedFiles.size();
    };

    "C++ units are read with the semantic kit when the toolchain's std could not be built"_test = [] {
        const std::map<std::string, std::string> sources {
            { "/p/src/main.cpp", "import std;\nint main() {}\n" },
            { "/p/src/zlib.c", "int crc(void) { return 0; }\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "app";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        s::TranslationUnit cxx;
        cxx.source = "/p/src/main.cpp";
        cxx.workDirectory = "/p";
        cxx.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", "-I/p/include", "-c", cxx.source };
        s::TranslationUnit c;
        c.source = "/p/src/zlib.c";
        c.workDirectory = "/p";
        c.arguments = { "/opt/gcc/bin/gcc", "-std=c11", "-c", c.source };
        set.units = { cxx, c };
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { set.toolchain, gcc_facts() } };
        s::Kit kit;
        kit.target = "x86_64-unknown-linux-gnu";
        kit.moduleMetadata = "/kit/lib/libc++.modules.json";
        kit.arguments = { "-nostdinc++" };
        kit.systemIncludeDirectories = { "/kit/include/c++/v1" };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.kit = &kit;
        input.preferKit = true;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.metadataReader = [](std::string_view manifest) {
            if (manifest == "/kit/lib/libc++.modules.json") return std::vector<s::ModuleEntry> { { "std", "/kit/share/libc++/v1/std.cppm", true, { "/kit/share/libc++/v1" }, {} } };
            return std::vector<s::ModuleEntry> { { "std", "/opt/gcc/include/c++/16/bits/std.cc", true, {}, {} } };
        };
        const auto plan = n::plan_engine(input);
        const auto entry_of = [&](std::string_view file) -> const n::EngineEntry* {
            const auto it = std::ranges::find_if(plan.entries, [&](const n::EngineEntry& entry) { return entry.file == file; });
            return it == plan.entries.end() ? nullptr : &*it;
        };
        const auto* main = entry_of("/p/src/main.cpp");
        expect(fatal(main != nullptr));
        expect(contains(main->arguments, "-nostdinc++") && contains(main->arguments, "-I/p/include") && !contains_prefix(main->arguments, "--gcc-install-dir"))
            << std::format("{}", main->arguments);
        expect(entry_of("/kit/share/libc++/v1/std.cppm") != nullptr) << "std comes from the kit";
        expect(entry_of("/opt/gcc/include/c++/16/bits/std.cc") == nullptr) << "and not from the toolchain";
        const auto* zlib = entry_of("/p/src/zlib.c");
        expect(fatal(zlib != nullptr));
        expect(zlib->arguments.front() == "/payload/clangd/bin/clang" && contains_prefix(zlib->arguments, "--gcc-install-dir")) << "a C unit keeps its toolchain";
    };

    "a kit plan without a toolchain"_test = [] {
        s::Database database;
        s::Set set;
        set.name = "inferred";
        s::TranslationUnit unit;
        unit.source = "/w/main.cpp";
        unit.workDirectory = "/w";
        unit.arguments = { "clang++", "-std=c++23", "-I/w/include", "-c", "/w/main.cpp" };
        set.units.push_back(unit);
        database.sets.push_back(set);
        s::Kit kit;
        kit.target = "x86_64-unknown-linux-gnu";
        kit.moduleMetadata = "/kit/lib/libc++.modules.json";
        kit.arguments = { "-nostdinc++" };
        kit.systemIncludeDirectories = { "/kit/include/c++/v1" };
        kit.sysroot = "/kit/sysroot";
        n::PlanInput input;
        input.database = &database;
        input.kit = &kit;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [](std::string_view) { return p::scan_source("import std;\n"); };
        input.metadataReader = [](std::string_view) {
            return std::vector<s::ModuleEntry> { { "std", "/kit/share/libc++/v1/std.cppm", true, { "/kit/share/libc++/v1" }, {} } };
        };
        const auto plan = n::plan_engine(input);
        expect(fatal(plan.entries.size() == 2u));
        const auto& main = plan.entries[0];
        expect(contains(main.arguments, "--sysroot=/kit/sysroot") && contains(main.arguments, "-I/w/include") && contains(main.arguments, "-std=c++23"));
        expect(std::ranges::count_if(main.arguments, [](const std::string& a) { return a.starts_with("-std="); }) == 1);
        const auto& std = plan.entries[1];
        expect(std.file == "/kit/share/libc++/v1/std.cppm");
        expect(contains(std.arguments, "/kit/share/libc++/v1"));
        expect(plan.issues.empty());
    };

    "an MSVC plan injects the MSVC STL's modules and drops the ones a build compiled"_test = [] {
        const std::string tools { "/VS/VC/Tools/MSVC/14.44.35207" };
        s::Database database;
        s::Set set;
        set.name = "greet";
        set.toolchain = "msvc";
        auto unit = [&](std::string source, std::vector<std::string> arguments) {
            s::TranslationUnit value;
            value.source = std::move(source);
            value.workDirectory = "/p/build";
            value.arguments = std::move(arguments);
            return value;
        };
        const std::string cl { tools + "/bin/Hostx64/x64/cl.exe" };
        set.units.push_back(unit(tools + "/modules/std.ixx", { cl, "/std:c++latest", "/EHsc", "/MDd", "-interface", "-c", tools + "/modules/std.ixx" }));
        set.units.push_back(unit("/p/src/greet.ixx", { cl, "/std:c++latest", "/EHsc", "/MDd", "-c", "/p/src/greet.ixx" }));
        set.units.push_back(unit("/p/src/main.cpp", { cl, "/std:c++latest", "/EHsc", "/MDd", "-c", "/p/src/main.cpp" }));
        database.sets.push_back(set);
        auto msvc = msvc_facts(s::Family::msvc);
        msvc.toolchain.stdlib->moduleMetadata = tools + "/modules/modules.json";
        std::map<std::string, ToolchainFacts, std::less<>> facts { { "msvc", msvc } };
        const std::map<std::string, std::string> sources {
            { tools + "/modules/std.ixx", "module;\n#include <vector>\nexport module std;\n" },
            { "/p/src/greet.ixx", "export module greet;\nimport std;\n" },
            { "/p/src/main.cpp", "import greet;\nimport std;\nint main() {}\n" },
        };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.metadataReader = [&](std::string_view manifest) {
            expect(manifest == tools + "/modules/modules.json");
            auto entries = s::parse_module_metadata(nlohmann::json::parse(R"({"version":1,"revision":0,"library":"microsoft/STL","module-sources":["std.ixx","std.compat.ixx"]})"),
                                                    tools + "/modules");
            return entries ? *entries : std::vector<s::ModuleEntry> {};
        };
        const auto plan = n::plan_engine(input);
        expect(plan.issues.empty()) << (plan.issues.empty() ? "" : plan.issues.front().message);
        expect(plan.stdUnits == 2u);
        int stdEntries { 0 };
        for (const auto& entry : plan.entries) {
            expect(entry.arguments.front() == "/payload/clangd/bin/clang++") << entry.arguments.front();
            if (entry.file.ends_with("std.ixx")) {
                ++stdEntries;
                expect(contains(entry.arguments, "-Wno-include-angled-in-module-purview") && contains(entry.arguments, "-fno-aligned-allocation"));
                expect(contains(entry.arguments, "-D__cpp_aligned_new=201606L")) << "std keeps what its importers are read with (issue #97)";
                expect(!contains(entry.arguments, "-interface"));
                expect(entry.arguments[entry.arguments.size() - 3] == "-x" && entry.arguments[entry.arguments.size() - 2] == "c++-module");
            }
            if (entry.file == "/p/src/greet.ixx") expect(contains(entry.arguments, "c++-module"));
        }
        expect(stdEntries == 1) << "the build's std.ixx unit is replaced by the injected one";
    };

    "options decide a unit's semantics when the database has them"_test = [] {
        s::SemanticOptions setOptions;
        setOptions.languageStandard = "c++23";
        setOptions.macros = { { "FROM_SET", "1", false } };
        setOptions.includeDirectories.system = { "/sdk/include" };
        setOptions.rawSemanticArguments = { { "clang", { "-nostdinc++" } }, { "msvc", { "/Zc:__cplusplus" } } };
        s::SemanticOptions unitOptions;
        unitOptions.languageStandard = "c++26";
        unitOptions.macros = { { "FROM_SET", std::nullopt, true } };
        unitOptions.includeDirectories.system = { "/unit/include" };
        unitOptions.rtti = false;
        const auto merged = n::effective_options(setOptions, unitOptions);
        expect(fatal(merged.has_value()));
        expect(merged->languageStandard == std::optional<std::string> { "c++26" }) << "a scalar takes the unit's value";
        expect(merged->macros.size() == 2u && merged->macros[0].name == "FROM_SET" && merged->macros[1].undefine) << "arrays concatenate, the set's first";
        expect(merged->includeDirectories.system == std::vector<std::string> { "/sdk/include", "/unit/include" });
        expect(n::effective_options(setOptions, std::nullopt).has_value() && !n::effective_options(std::nullopt, std::nullopt).has_value());

        const auto gnu = n::options_arguments(*merged, s::Family::clang, "/llvm/bin/clang++", "/p/a.cpp");
        expect(gnu.front() == "/llvm/bin/clang++" && gnu.back() == "/p/a.cpp");
        expect(contains(gnu, "-std=c++26") && contains(gnu, "-DFROM_SET=1") && contains(gnu, "-UFROM_SET") && contains(gnu, "-fno-rtti") && contains(gnu, "-nostdinc++"));
        expect(!contains(gnu, "/Zc:__cplusplus")) << "raw arguments of another family stay out";
        const auto cl = n::options_arguments(*merged, s::Family::msvc, "cl.exe", "C:/p/a.cpp");
        expect(contains(cl, "/std:c++latest") && contains(cl, "/DFROM_SET=1") && contains(cl, "/GR-") && contains(cl, "/external:I") && contains(cl, "/Zc:__cplusplus"));

        // In a plan the options win over what the arguments say.
        s::Database database;
        s::Set set;
        set.name = "app";
        set.toolchain = "gcc";
        set.options = setOptions;
        s::TranslationUnit unit;
        unit.source = "/p/src/main.cpp";
        unit.workDirectory = "/p";
        unit.arguments = { "/opt/gcc/bin/g++", "-std=c++20", "-DFROM_ARGUMENTS", "-c", "/p/src/main.cpp" };
        set.units.push_back(unit);
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { "gcc", gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [](std::string_view) { return p::scan_source("int main() {}\n"); };
        const auto plan = n::plan_engine(input);
        expect(fatal(plan.entries.size() == 1u));
        const auto& arguments = plan.entries.front().arguments;
        expect(contains(arguments, "-DFROM_SET=1") && contains(arguments, "-std=c++23"));
        expect(!contains(arguments, "-DFROM_ARGUMENTS") && !contains(arguments, "-std=c++20"));

        // Options the S1 library derived restate the arguments: the arguments are what is compiled.
        database.sets.front().optionsDerived = true;
        const auto derived = n::plan_engine(input);
        expect(fatal(derived.entries.size() == 1u));
        const auto& restated = derived.entries.front().arguments;
        expect(contains(restated, "-DFROM_ARGUMENTS") && contains(restated, "-std=c++20"));
        expect(!contains(restated, "-DFROM_SET=1"));
    };

    "a kit plan excludes std when the macOS SDK is missing"_test = [] {
        // usable plan W5.4 / experiment E15: without the SDK a kit that needs it cannot build std;
        // the importing unit leaves the engine database with an sdk-missing issue instead of being
        // sent to clangd, where it would never answer. A unit that does not need std is unaffected.
        s::Database database;
        s::Set set;
        set.name = "inferred";
        auto unit = [](std::string source, std::vector<std::string> arguments) {
            s::TranslationUnit value;
            value.source = std::move(source);
            value.workDirectory = "/w";
            value.arguments = std::move(arguments);
            return value;
        };
        set.units.push_back(unit("/w/uses-std.cpp", { "clang++", "-std=c++23", "-c", "/w/uses-std.cpp" }));
        set.units.push_back(unit("/w/plain.cpp", { "clang++", "-std=c++23", "-c", "/w/plain.cpp" }));
        database.sets.push_back(set);
        s::Kit kit;
        kit.target = "arm64-apple-macos11";
        kit.moduleMetadata = "/kit/lib/libc++.modules.json";
        kit.systemIncludeDirectories = { "/kit/include/c++/v1" };
        kit.requirements = { "macos-sdk" };
        const std::map<std::string, std::string> sources {
            { "/w/uses-std.cpp", "import std;\nint main() {}\n" },
            { "/w/plain.cpp", "int f() { return 0; }\n" },
        };
        n::PlanInput input;
        input.database = &database;
        input.kit = &kit;
        input.macosSdk.clear();   // not found: this test does not need a macOS machine to prove it
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.metadataReader = [](std::string_view) {
            return std::vector<s::ModuleEntry> { { "std", "/kit/share/libc++/v1/std.cppm", true, { "/kit/share/libc++/v1" }, {} } };
        };
        const auto plan = n::plan_engine(input);
        std::set<std::string> files;
        for (const auto& entry : plan.entries) files.insert(entry.file);
        expect(!files.contains("/w/uses-std.cpp")) << "left out: it cannot build without the SDK";
        expect(files.contains("/w/plain.cpp")) << "unaffected: it does not need std";
        expect(plan.excludedFiles.size() == 1u && plan.excludedFiles.front() == "/w/uses-std.cpp");
        expect(plan.stdUnits == 0u) << "std itself is not injected: nothing would import it successfully";
        const auto has_issue = [&](std::string_view code) {
            return std::ranges::any_of(plan.issues, [&](const n::PlanIssue& issue) { return issue.code == code; });
        };
        expect(has_issue("sdk-missing"));

        // Once the SDK is available, the same workspace builds std normally.
        input.macosSdk = "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk";
        const auto withSdk = n::plan_engine(input);
        std::set<std::string> filesWithSdk;
        for (const auto& entry : withSdk.entries) filesWithSdk.insert(entry.file);
        expect(filesWithSdk.contains("/w/uses-std.cpp") && filesWithSdk.contains("/w/plain.cpp"));
        expect(withSdk.stdUnits == 1u);
        expect(std::ranges::none_of(withSdk.issues, [](const n::PlanIssue& issue) { return issue.code == "sdk-missing"; }));
    };

    "prime units and module hints"_test = [] {
        const std::map<std::string, std::string> sources {
            { "/p/src/main.cpp", "import std;\nimport app;\nint main() {}\n" },
            { "/p/src/app.cppm", "export module app;\nexport import :part;\nimport lib;\n" },
            { "/p/src/part.cppm", "export module app:part;\nimport lib;\n" },
            { "/p/src/lib.cppm", "export module lib;\nimport std;\n" },
            { "/p/src/lib.cpp", "module lib;\n" },
        };
        s::Database database;
        s::Set set;
        set.name = "app";
        set.toolchain = "gcc";
        for (const auto& [path, text] : sources) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/p";
            unit.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-fmodules", "-c", path };
            set.units.push_back(std::move(unit));
        }
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { "gcc", gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.metadataReader = [](std::string_view) {
            return std::vector<s::ModuleEntry> { { "std", "/opt/gcc/include/c++/16/bits/std.cc", true, {}, {} },
                                                 { "std.compat", "/opt/gcc/include/c++/16/bits/std.compat.cc", true, {}, {} } };
        };
        input.primeDirectory = "/cache/prime";
        input.moduleHintDirectory = "/cache/hints";
        const auto plan = n::plan_engine(input);
        expect(plan.issues.empty()) << (plan.issues.empty() ? "" : plan.issues.front().message);

        const auto hint = [](std::string_view file) { return mcppls::base::join_path("/cache/hints", file); };
        const auto entry_for = [&](std::string_view file) -> const n::EngineEntry* {
            const auto it = std::ranges::find_if(plan.entries, [&](const n::EngineEntry& entry) { return entry.file == file; });
            return it == plan.entries.end() ? nullptr : &*it;
        };
        const auto* main = entry_for("/p/src/main.cpp");
        expect(fatal(main != nullptr));
        expect(main->provides.empty());
        expect(contains(main->moduleHints, "-fmodule-file=app=" + hint("app.pcm")));
        expect(contains(main->moduleHints, "-fmodule-file=app:part=" + hint("app-part.pcm"))) << "a module reached through another is named too";
        expect(contains(main->moduleHints, "-fmodule-file=lib=" + hint("lib.pcm")));
        expect(contains(main->moduleHints, "-fmodule-file=std=" + hint("std.pcm")));
        expect(!contains_prefix(main->moduleHints, "-fmodule-output=")) << "a unit that provides nothing produces nothing";

        const auto* app = entry_for("/p/src/app.cppm");
        expect(fatal(app != nullptr));
        expect(app->provides == "app");
        expect(contains(app->moduleHints, "-fmodule-output=" + hint("app.pcm")));
        expect(contains(app->moduleHints, "-fmodule-file=lib=" + hint("lib.pcm")) && contains(app->moduleHints, "-fmodule-file=std=" + hint("std.pcm")));
        expect(!contains(app->moduleHints, "-fmodule-file=app=" + hint("app.pcm"))) << "a module does not reach itself";
        const auto* part = entry_for("/p/src/part.cppm");
        expect(fatal(part != nullptr));
        expect(contains(part->moduleHints, "-fmodule-output=" + hint("app-part.pcm")));
        const auto* implementation = entry_for("/p/src/lib.cpp");
        expect(fatal(implementation != nullptr));
        expect(contains(implementation->moduleHints, "-fmodule-file=lib=" + hint("lib.pcm"))) << "an implementation unit reaches its interface";
        expect(!contains_prefix(implementation->moduleHints, "-fmodule-output="));
        const auto* compat = entry_for("/opt/gcc/include/c++/16/bits/std.compat.cc");
        expect(fatal(compat != nullptr));
        expect(contains(compat->moduleHints, "-fmodule-output=" + hint("std.compat.pcm")) && contains(compat->moduleHints, "-fmodule-file=std=" + hint("std.pcm")));

        // Prime units: one per importable module except partitions, each importing its module.
        std::set<std::string> primed;
        for (const auto& module : plan.modules) {
            if (module.name == "app:part") expect(module.primeFile.empty()) << "a partition is built through its primary module";
            if (module.name == "app") expect(contains(module.requires_, "lib") && contains(module.requires_, "app:part"));
            if (!module.primeFile.empty()) primed.insert(module.name);
        }
        expect(primed == std::set<std::string> { "app", "lib", "std", "std.compat" });
        for (const auto& [file, content] : plan.primeSources) {
            const auto* prime = entry_for(file);
            expect(fatal(prime != nullptr));
            expect(fatal(prime->imports.size() == 1u));
            expect(content == std::format("import {};\n", prime->imports.front()));
            expect(contains(prime->moduleHints, std::format("-fmodule-file={}={}", prime->imports.front(), hint(prime->imports.front() + ".pcm"))));
            expect(!contains(prime->arguments, "c++-module")) << "a prime unit is not a module unit";
        }

        // Hints are written before the source, and a database without them is the plan's structure.
        const auto written = n::to_compile_commands(plan);
        const auto structure = n::to_compile_commands(plan, false);
        for (std::size_t i { 0 }; i < plan.entries.size(); ++i) {
            const auto arguments = written[i]["arguments"].get<std::vector<std::string>>();
            expect(arguments.back() == plan.entries[i].file);
            expect(arguments.size() == plan.entries[i].arguments.size() + plan.entries[i].moduleHints.size());
            expect(structure[i]["arguments"].get<std::vector<std::string>>() == plan.entries[i].arguments);
        }

        // Without a hint directory the plan has none.
        input.moduleHintDirectory.clear();
        const auto plain = n::plan_engine(input);
        expect(std::ranges::all_of(plain.entries, [](const n::EngineEntry& entry) { return entry.moduleHints.empty(); }));
    };


    // Issue #30: the model cache must give the plan exactly what the producer's model gave it. Options the S1 library
    // derived from the arguments (spec::complete_options) were read back as stated ones, and the plan then built the
    // engine's arguments from them: reordered, -O2 and -g dropped, a different command for clangd's module cache, and
    // every BMI of the cold start rebuilt on the warm one.
    "a model read back from the cache is planned exactly as the producer's model was"_test = [] {
        s::Database database;
        database.hasIde = true;
        s::Toolchain gcc;
        gcc.family = s::Family::gcc;
        gcc.driver = "/opt/gcc/bin/g++";
        database.toolchains.emplace_back("gcc-16.1.0-x86_64-linux-gnu", gcc);
        s::Set set;
        set.name = "pkg";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        for (const std::string path : { "/p/src/main.cpp", "/p/src/core.cpp" }) {
            s::TranslationUnit unit;
            unit.source = path;
            unit.workDirectory = "/p";
            unit.arguments = { "/opt/gcc/bin/g++", "-I/p/include", "-isystem/opt/dep/include", "-std=c++23", "-O2", "-g",
                               "-DX=1", "-Wall", "-c", path, "-o", path + ".o" };
            set.units.push_back(std::move(unit));
        }
        database.sets.push_back(std::move(set));
        s::complete_options(database);
        expect(fatal(database.sets[0].optionsDerived)) << "the S1 library derived them";
        std::map<std::string, ToolchainFacts, std::less<>> facts { { database.sets[0].toolchain, gcc_facts() } };
        const auto plan_of = [&](const s::Database& planned) {
            n::PlanInput input;
            input.database = &planned;
            input.facts = &facts;
            input.engineDriverDirectory = "/payload/clangd/bin";
            input.scanner = [](std::string_view) { return p::ScanResult {}; };
            return n::plan_engine(input);
        };
        p::ProjectModel model;
        model.root = "/p";
        model.source = p::SourceKind::mcpp;
        model.database = database;
        const auto restored = p::model_from_json(p::model_to_json(model));
        expect(fatal(restored.has_value()));
        expect(restored->database.sets[0].optionsDerived && restored->database.sets[0].units[0].optionsDerived == database.sets[0].units[0].optionsDerived);
        const auto cold = plan_of(database);
        const auto warm = plan_of(restored->database);
        expect(fatal(cold.entries.size() == warm.entries.size() && !cold.entries.empty()));
        for (std::size_t i { 0 }; i < cold.entries.size(); ++i) {
            expect(cold.entries[i].arguments == warm.entries[i].arguments)
                << cold.entries[i].file << ":\n cold " << std::format("{}", cold.entries[i].arguments) << "\n warm " << std::format("{}", warm.entries[i].arguments);
            expect(contains(warm.entries[i].arguments, "-O2") && contains(warm.entries[i].arguments, "-g")) << std::format("{}", warm.entries[i].arguments);
        }
    };


    // G-1 (plan 2026-09-30): GalTranslPP defines _RANGES_ -- MSVC STL's own guard of <ranges> -- for every unit, to keep
    // the <ranges> its global module fragments include textually from clashing with `import std`. The build compiles std
    // on its own, without the project's macros; the engine built it with the representative unit's, and its std had no
    // std::views. libstdc++'s guard is _GLIBCXX_RANGES, so a prefix rule (_GLIBCXX_*) would bring the defect back.
    "std is built without the project's own macros, and keeps the standard library's configuration"_test = [] {
        const std::map<std::string, std::string> sources {
            { "/p/src/app.cpp", "import std;\nint main() {}\n" },
        };
        s::Database database;
        database.hasIde = true;
        s::Set set;
        set.name = "app";
        set.hasIde = true;
        set.toolchain = "gcc-16.1.0-x86_64-linux-gnu";
        s::TranslationUnit unit;
        unit.source = "/p/src/app.cpp";
        unit.workDirectory = "/p";
        unit.arguments = { "/opt/gcc/bin/g++", "-std=c++23", "-D_RANGES_", "-D", "_GLIBCXX_RANGES", "-DNOMINMAX", "-U_FOO",
                           "-D_GLIBCXX_ASSERTIONS", "-D_ITERATOR_DEBUG_LEVEL=0", "-D_HAS_EXCEPTIONS=1", "-include", "/p/pch.h",
                           "-I/p/include", "-c", "/p/src/app.cpp" };
        set.units.push_back(std::move(unit));
        database.sets.push_back(set);
        std::map<std::string, ToolchainFacts, std::less<>> facts { { set.toolchain, gcc_facts() } };
        n::PlanInput input;
        input.database = &database;
        input.facts = &facts;
        input.engineDriverDirectory = "/payload/clangd/bin";
        input.scanner = [&](std::string_view path) {
            const auto it = sources.find(std::string { path });
            return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
        };
        input.metadataReader = [](std::string_view) {
            return std::vector<s::ModuleEntry> { { "std", "/opt/gcc/include/c++/16/bits/std.cc", true, {}, {} } };
        };
        const auto plan = n::plan_engine(input);
        const auto std_entry = std::ranges::find_if(plan.entries, [](const n::EngineEntry& entry) { return entry.provides == "std"; });
        const auto app_entry = std::ranges::find_if(plan.entries, [](const n::EngineEntry& entry) { return entry.file == "/p/src/app.cpp"; });
        expect(fatal(std_entry != plan.entries.end() && app_entry != plan.entries.end()));
        const auto& std_arguments = std_entry->arguments;
        for (const std::string_view gone : { "-D_RANGES_", "_GLIBCXX_RANGES", "-DNOMINMAX", "-U_FOO", "-include", "/p/pch.h" }) {
            expect(!contains(std_arguments, gone)) << gone << " reached std: " << std::format("{}", std_arguments);
        }
        for (const std::string_view kept : { "-D_GLIBCXX_ASSERTIONS", "-D_ITERATOR_DEBUG_LEVEL=0", "-D_HAS_EXCEPTIONS=1", "-std=c++23", "-I/p/include" }) {
            expect(contains(std_arguments, kept)) << kept << " is missing from std: " << std::format("{}", std_arguments);
        }
        expect(contains(app_entry->arguments, "-D_RANGES_") && contains(app_entry->arguments, "-include")) << "the unit itself keeps its macros";
        expect(n::standard_library_macro("_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST") && !n::standard_library_macro("_LIBCPP_RANGES")
               && !n::standard_library_macro("_GLIBCXX_VECTOR") && !n::standard_library_macro("_RANGES_"));
    };

    // Issue #95: std's representative is chosen by set, then by unit, from what the build describes. The shape of the
    // report: a target set whose generated interface imports std and whose main.cpp may or may not, and a build program
    // set whose .cpp imports std. Before, an `import std` typed into main.cpp made it the representative and removing it
    // moved std to the build program's unit -- another command, a restart of clangd, every module prepared again.
    "std's representative is chosen by set, then by unit, and an edit buffer does not move it (issue 95)"_test = [] {
        const std::string target { "gcc-16.1.0-x86_64-linux-gnu" };
        // One toolchain for both configurations, as in the report: the default context then reads the build programs too.
        const std::string host { target };
        const auto unit = [](std::string source, std::vector<std::string> flags, std::vector<std::string> requires_, std::optional<s::Role> role) {
            s::TranslationUnit each;
            each.source = source;
            each.workDirectory = "/p";
            each.arguments = { "/opt/gcc/bin/g++", "-std=c++23" };
            each.arguments.insert(each.arguments.end(), flags.begin(), flags.end());
            each.arguments.insert(each.arguments.end(), { "-c", source });
            each.requiredModules = std::move(requires_);
            each.role = role;
            return each;
        };
        const auto database_with = [&](std::vector<std::string> mainRequires) {
            s::Database database;
            database.hasIde = true;
            s::Set hui;
            hui.name = "hui";
            hui.hasIde = true;
            hui.toolchain = target;
            hui.units.push_back(unit("/p/target/hcg/src_app.cppm", { "-I/p/huxerui/include", "-g", "-Wno-unknown-attributes" }, { "std" }, s::Role::unknown));
            hui.units.back().providedModules.emplace_back("app", "");
            hui.units.push_back(unit("/p/src/main.cpp", { "-I/p/huxerui/include", "-g", "-Wno-unknown-attributes" }, mainRequires, s::Role::non_module));
            hui.generated.push_back(s::GeneratedFile { "/cache/hcg/src_app.cppm", "/p/target/hcg/src_app.cppm", "source", "hcg:app",
                                                       { "/p/src/app.cppm", "/tools/hcg" }, {}, {}, {} });
            s::Set programs;
            programs.name = "hui:build";
            programs.hasIde = true;
            programs.configuration = std::string { s::BUILD_PROGRAM_CONFIGURATION };
            programs.toolchain = host;
            programs.units.push_back(unit("/p/deps/openkal/src/x.cpp", { "-I/p/deps/openkal/include" }, { "std" }, s::Role::non_module));
            database.sets.push_back(std::move(programs));   // first in the database: the order alone must not decide
            database.sets.push_back(std::move(hui));
            return database;
        };
        std::map<std::string, ToolchainFacts, std::less<>> facts { { target, gcc_facts() }, { host, gcc_facts() } };
        std::map<std::string, std::string> sources {
            { "/p/target/hcg/src_app.cppm", "export module app;\nimport std;\n" },
            { "/p/src/main.cpp", "import app;\nint main() {}\n" },
            { "/p/deps/openkal/src/x.cpp", "import std;\n" },
            { "/p/src/app.cppm", "export module app;\nimport std;\n" },
        };
        const auto plan_of = [&](const s::Database& database, std::vector<std::string> editing, std::vector<std::string> open = {}) {
            n::PlanInput input;
            input.database = &database;
            input.facts = &facts;
            input.engineDriverDirectory = "/payload/clangd/bin";
            input.scanner = [&](std::string_view path) {
                const auto it = sources.find(std::string { path });
                return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
            };
            input.metadataReader = [](std::string_view) {
                return std::vector<s::ModuleEntry> { { "std", "/opt/gcc/include/c++/16/bits/std.cc", true, {}, {} } };
            };
            input.editingSources = std::move(editing);
            input.openSources = std::move(open);
            return n::plan_engine(input);
        };
        const auto std_arguments = [](const n::EnginePlan& plan) {
            const auto entry = std::ranges::find_if(plan.entries, [](const n::EngineEntry& each) { return each.provides == "std"; });
            return entry == plan.entries.end() ? std::vector<std::string> {} : entry->arguments;
        };

        // S1a: the targets' set before the build programs', and in it the first unit that is no interface.
        const auto quiet = plan_of(database_with({ "app" }), {});
        expect(quiet.stdRepresentative == "/p/src/main.cpp") << quiet.stdRepresentative;
        expect(fatal(!std_arguments(quiet).empty()));
        expect(contains(std_arguments(quiet), "-I/p/huxerui/include") && !contains(std_arguments(quiet), "-I/p/deps/openkal/include"))
            << std::format("{}", std_arguments(quiet));

        // S1b: `import std` typed into main.cpp (the buffer, within the edit window), and main.cpp's model listing std:
        // std's command is the same argument for argument.
        sources["/p/src/main.cpp"] = "import std;\nimport app;\nint main() {}\n";
        const auto typed = plan_of(database_with({ "app" }), { "/p/src/main.cpp" });
        sources["/p/src/main.cpp"] = "import app;\nint main() {}\n";
        const auto saved = plan_of(database_with({ "std", "app" }), {});
        expect(std_arguments(typed) == std_arguments(quiet)) << std::format("{}\n{}", std_arguments(typed), std_arguments(quiet));
        expect(std_arguments(saved) == std_arguments(quiet)) << std::format("{}\n{}", std_arguments(saved), std_arguments(quiet));
        expect(typed.stdRepresentative == quiet.stdRepresentative && saved.stdRepresentative == quiet.stdRepresentative);
        // The same with the targets first in the database, the reporter's order: there the typed import moved std from the
        // build program's unit to main.cpp and back.
        {
            const auto targets_first = [&](std::vector<std::string> mainRequires) {
                s::Database database { database_with(std::move(mainRequires)) };
                std::ranges::rotate(database.sets, database.sets.begin() + 1);
                return database;
            };
            const auto before = plan_of(targets_first({ "app" }), {});
            sources["/p/src/main.cpp"] = "import std;\nimport app;\nint main() {}\n";
            const auto during = plan_of(targets_first({ "app" }), { "/p/src/main.cpp" });
            sources["/p/src/main.cpp"] = "import app;\nint main() {}\n";
            expect(std_arguments(during) == std_arguments(before)) << std::format("{}\n{}", std_arguments(during), std_arguments(before));
            expect(std_arguments(before) == std_arguments(quiet));
        }

        // S1d: two target sets, only the second with an importer of std: the representative is in the second.
        {
            s::Database database { database_with({ "app" }) };
            s::Set plain;
            plain.name = "plain";
            plain.hasIde = true;
            plain.toolchain = target;
            plain.units.push_back(unit("/p/plain/plain.cpp", { "-I/p/plain/include" }, { "app" }, s::Role::non_module));
            database.sets.insert(database.sets.begin(), std::move(plain));
            sources["/p/plain/plain.cpp"] = "import app;\n";
            const auto plan = plan_of(database, {});
            expect(plan.stdRepresentative == "/p/src/main.cpp") << plan.stdRepresentative;
        }

        // S1c: a context of build programs only keeps its own set.
        {
            const s::Database database { database_with({ "app" }) };
            n::PlanInput input;
            input.database = &database;
            input.contextSet = "hui:build";
            input.facts = &facts;
            input.engineDriverDirectory = "/payload/clangd/bin";
            input.scanner = [&](std::string_view path) {
                const auto it = sources.find(std::string { path });
                return it == sources.end() ? p::ScanResult {} : p::scan_source(it->second);
            };
            input.metadataReader = [](std::string_view) {
                return std::vector<s::ModuleEntry> { { "std", "/opt/gcc/include/c++/16/bits/std.cc", true, {}, {} } };
            };
            const auto plan = n::plan_engine(input);
            expect(plan.stdRepresentative == "/p/deps/openkal/src/x.cpp") << plan.stdRepresentative;
        }

        // G1a: the authored file of the generated unit, open in the editor, is a shadowed source: no ambiguous-module, not
        // in the database, not left out; ide.generated names it, so it is generated-from the step.
        const auto opened = plan_of(database_with({ "app" }), {}, { "/p/src/app.cppm" });
        expect(std::ranges::none_of(opened.issues, [](const n::PlanIssue& issue) { return issue.code == "ambiguous-module"; }));
        expect(fatal(opened.shadowedSources.size() == 1u));
        const auto& shadow = opened.shadowedSources.front();
        expect(shadow.source == "/p/src/app.cppm" && shadow.module == "app" && shadow.provider == "/p/target/hcg/src_app.cppm");
        expect(shadow.kind == "generated-from" && shadow.step == "hcg:app" && !shadow.stated) << shadow.kind << " " << shadow.step;
        expect(!contains(opened.excludedFiles, "/p/src/app.cppm"));
        expect(std::ranges::none_of(opened.entries, [](const n::EngineEntry& entry) { return entry.file == "/p/src/app.cppm"; }));
        expect(std_arguments(opened) == std_arguments(quiet)) << "an open file is never std's representative";

        // What the authored file imports and the build's copy does not (a transform removed it) asks for nothing.
        {
            sources["/p/src/app.cppm"] = "export module app;\nimport std;\nimport hcg.markup;\n";
            const auto plan = plan_of(database_with({ "app" }), {}, { "/p/src/app.cppm" });
            sources["/p/src/app.cppm"] = "export module app;\nimport std;\n";
            expect(std::ranges::none_of(plan.issues, [](const n::PlanIssue& issue) { return issue.file == "/p/src/app.cppm"; }));
            expect(plan.stubModules.empty()) << std::format("{}", plan.stubModules);
        }

        // A stated origin (S1 0.4.0, S1-7.2-16) names the file without asking the step's inputs: still no second provider.
        {
            s::Database database { database_with({ "app" }) };
            database.sets.back().generated.front().inputs = { "/p/src/app.cppm", "/p/templates/base.cppm" };   // two: no inference
            database.sets.back().generated.front().origin = "/p/src/app.cppm";
            const auto plan = plan_of(database, {}, { "/p/src/app.cppm" });
            expect(std::ranges::none_of(plan.issues, [](const n::PlanIssue& issue) { return issue.code == "ambiguous-module"; }));
            expect(fatal(plan.shadowedSources.size() == 1u));
            expect(plan.shadowedSources.front().kind == "generated-from" && plan.shadowedSources.front().stated);
        }

        // ... and without ide.generated, a file outside the build.
        {
            s::Database database { database_with({ "app" }) };
            database.sets.back().generated.clear();
            const auto plan = plan_of(database, {}, { "/p/src/app.cppm" });
            expect(fatal(plan.shadowedSources.size() == 1u));
            expect(plan.shadowedSources.front().kind == "outside-build");
        }

        // G1b: two units of the build providing one module stay an ambiguity.
        {
            s::Database database { database_with({ "app" }) };
            database.sets.back().units.push_back(unit("/p/src/app.cppm", {}, { "std" }, s::Role::module_interface));
            database.sets.back().units.back().providedModules.emplace_back("app", "");
            const auto plan = plan_of(database, {});
            expect(std::ranges::any_of(plan.issues, [](const n::PlanIssue& issue) { return issue.code == "ambiguous-module"; }));
            expect(plan.shadowedSources.empty());
        }
    };

}};
