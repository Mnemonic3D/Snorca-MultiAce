#!/usr/bin/env python3
"""Compile and run the multiACE matcher and print-request tests offline.
Usage: python3 scripts/test_snorca_multi_mode.py BUILD_DIRECTORY
"""

from pathlib import Path
import subprocess
import sys


root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
source = (root / "src/slic3r/Utils/MultiACE.cpp").read_text()

matcher_start = source.index("namespace {", source.index("// SNORCA: automatic plan"))
matcher_end = source.index("// SNORCA: multiACE puts its initial")
matcher = source[matcher_start:matcher_end]
matcher = matcher.replace("MultiACE::snorca_assign_head_targets", "assign")
matcher = matcher.replace(
    "const std::set<int>& used_filaments)", "const std::set<int>& used_filaments = {})"
)
# 2026-12-05: the assignment also takes the synced spool identities (defaults as in MultiACE.hpp).
matcher = matcher.replace(
    "const std::set<int>& used_filaments,", "const std::set<int>& used_filaments = {},"
)
matcher = matcher.replace(
    "const std::map<int, std::string>& feed_identities,",
    "const std::map<int, std::string>& feed_identities = {},",
)
matcher = matcher.replace("const std::map<std::string, std::string>& approved, bool *clear_match)",
                          "const std::map<std::string, std::string>& approved = {}, bool *clear_match = nullptr)")
(out / "matcher.inc").write_text(matcher)

request_start = source.index('    json body = {{"token"')
request_end = source.index('    BOOST_LOG_TRIVIAL(warning) << "multiACE: print options bed=')
(out / "request.inc").write_text(
    """json request(const json& rep, const json& st,
             const std::map<std::string, std::string>& asn, std::string& reason,
             const std::map<std::string, std::string>& options = {}, int legacy_pa = -1) {
    struct { const std::map<std::string, std::string>& extended_info; } up{options};
    std::string token = "test", m_review_before_pa_choice;
    json chosen = json::object();
    bool bed_mesh = false, flow_cal = options.count("snorca_print_pa_tools") && !options.at("snorca_print_pa_tools").empty();
"""
    + source[request_start:request_end]
    + "return body;\n}\n"
)

upload_start = source.index("    int snorca = snorca_auto_start(upload_data")
upload_end = source.index('    BOOST_LOG_TRIVIAL(warning) << "multiACE: automatic start result', upload_start)
(out / "upload_choice.inc").write_text(source[upload_start:upload_end])

case = root / "tests/slic3rutils/SnorcaMultiMode_standalone.cpp"
binary = out / "check"
subprocess.run(
    [
        "c++", "-std=c++17", "-O0", "-I", str(root / "src"),
        "-I", str(root / "deps_src"), "-I", str(out), str(case), "-o", str(binary),
    ],
    check=True,
)
subprocess.run([str(binary)], check=True)

dispatch = source[source.index("int MultiACE::snorca_auto_start("):source.index("bool MultiACE::upload(")]
dispatch = dispatch.replace("MultiACE::snorca_auto_start", "Client::snorca_auto_start")
dispatch = dispatch.replace("snorca_assign_head_targets(", "assign(")
(out / "review_dispatch.inc").write_text(dispatch)
case = root / "tests/slic3rutils/SnorcaReviewSend_standalone.cpp"
binary = out / "check_review_send"
subprocess.run(["c++", "-std=c++17", "-O0", "-I", str(root / "src"), "-I", str(root / "deps_src"),
                "-I", str(out), str(case), "-o", str(binary), "-lcrypto", "-lz"], check=True)
subprocess.run([str(binary), str(out)], check=True)
