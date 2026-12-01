/**
 * \file test_extractor.cpp
 * \brief Code extractor unit test
 * \author Jean-Roland Gosse

    This file is part of LCSF Generator.

    LCSF Generator is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    LCSF Generator is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this project. If not, see <https://www.gnu.org/licenses/>
 */

#include <QFile>
#include <gtest/gtest.h>

#include "codeextractor.h"
#include "rustextractor.h"
#include "test_data.h"

TEST(test_extractor, a_extraction) {
    // Get model file data
    QFile file(MODEL_MAIN_A_PATH);

    if (!file.open(QIODevice::ReadOnly)) {
        FAIL() << " Couldn't open file: " + file.errorString().toStdString();
    }
    QTextStream file_content(&file);
    CodeExtractor test_extractor;

    // Check extraction and extraction status
    ASSERT_FALSE(test_extractor.getExtractionComplete());
    test_extractor.extractFromSourceFile(protocol_name, &file_content, cmd_list);
    ASSERT_TRUE(test_extractor.getExtractionComplete());
    file.close();

    // Check output
    ASSERT_EQ(test_extractor.getUnknownIncludes().toStdString(), a_unk_inc.toStdString());
    ASSERT_EQ(test_extractor.getUnknownDefinitions().toStdString(), a_unk_def.toStdString());
    ASSERT_EQ(test_extractor.getUnknownPrivateFunctions().toStdString(), a_unk_pri_fct.toStdString());
    ASSERT_EQ(test_extractor.getUnknownPublicFunctions().toStdString(), a_unk_pub_fct.toStdString());
    ASSERT_EQ(test_extractor.getUnknownPublicFunctionsHeaders().toStdString(), a_unk_pub_hdr.toStdString());
    ASSERT_EQ(test_extractor.getDefaultCommandHandler().toStdString(), a_def_cmd_hdl.toStdString());

    QStringList cmdFcnList = test_extractor.getCommandFunctions();
    for (int idx = 0; idx < b_cmd_fct.count(); idx++) {
        ASSERT_EQ(cmdFcnList.at(idx).toStdString(), a_cmd_fct.at(idx).toStdString());
    }
}

TEST(test_extractor, b_extraction) {
    // Get model file data
    QFile file(MODEL_MAIN_B_PATH); // Note: Test should be run from build/ for this path to work

    if (!file.open(QIODevice::ReadOnly)) {
        FAIL() << " Couldn't open file: " + file.errorString().toStdString();
    }
    QTextStream file_content(&file);
    CodeExtractor test_extractor;

    // Check extraction and extraction status
    ASSERT_FALSE(test_extractor.getExtractionComplete());
    test_extractor.extractFromSourceFile(protocol_name, &file_content, cmd_list);
    ASSERT_TRUE(test_extractor.getExtractionComplete());
    file.close();

    // Check output
    ASSERT_EQ(test_extractor.getUnknownIncludes().toStdString(), b_unk_inc.toStdString());
    ASSERT_EQ(test_extractor.getUnknownDefinitions().toStdString(), b_unk_def.toStdString());
    ASSERT_EQ(test_extractor.getUnknownPrivateFunctions().toStdString(), b_unk_pri_fct.toStdString());
    ASSERT_EQ(test_extractor.getUnknownPublicFunctions().toStdString(), b_unk_pub_fct.toStdString());
    ASSERT_EQ(test_extractor.getUnknownPublicFunctionsHeaders().toStdString(), b_unk_pub_hdr.toStdString());
    ASSERT_EQ(test_extractor.getDefaultCommandHandler().toStdString(), b_def_cmd_hdl.toStdString());

    QStringList cmdFcnList = test_extractor.getCommandFunctions();
    for (int idx = 0; idx < b_cmd_fct.count(); idx++) {
        ASSERT_EQ(cmdFcnList.at(idx).toStdString(), b_cmd_fct.at(idx).toStdString());
    }
}

// Command of cmd_list named name
static Command *findCommand(QString name) {
    for (Command *command : cmd_list) {
        if (command->getName() == name) {
            return command;
        }
    }
    return nullptr;
}

// Regression: the handler and prototype of a command removed from the description are dropped, and
// every other handler keeps its own body
TEST(test_extractor, c_removed_command_dropped) {
    QFile file(MODEL_MAIN_B_PATH);

    if (!file.open(QIODevice::ReadOnly)) {
        FAIL() << " Couldn't open file: " + file.errorString().toStdString();
    }
    QTextStream file_content(&file);
    QList<Command *> kept_cmd_list = cmd_list;
    kept_cmd_list.removeOne(findCommand("CC3"));
    CodeExtractor test_extractor;

    test_extractor.extractFromSourceFile(protocol_name, &file_content, kept_cmd_list);
    file.close();

    QString expected_def = b_unk_def;
    expected_def.remove("static bool TestExecuteCC3(test_cmd_payload_t *pCmdPayload);\n");
    ASSERT_EQ(test_extractor.getUnknownDefinitions().toStdString(), expected_def.toStdString());
    ASSERT_EQ(test_extractor.getUnknownPrivateFunctions().toStdString(), b_unk_pri_fct.toStdString());
    QStringList cmdFcnList = test_extractor.getCommandFunctions();
    ASSERT_EQ(cmdFcnList.count(), kept_cmd_list.count());
    for (int idx = 0; idx < kept_cmd_list.count(); idx++) {
        int model_idx = cmd_list.indexOf(kept_cmd_list.at(idx));
        ASSERT_EQ(cmdFcnList.at(idx).toStdString(), b_cmd_fct.at(model_idx).toStdString());
    }
}

// Regression: a handler goes to the command of its whole name, not to one its name starts with
TEST(test_extractor, c_handler_matched_by_whole_name) {
    QString source = "// *** Definitions ***\n"
                     "// *** Private Functions ***\n"
                     "static bool TestExecuteCC10(test_cmd_payload_t *pCmdPayload) {\n"
                     "    return true;\n"
                     "}\n"
                     "\n"
                     "// *** Public Functions ***\n";
    QTextStream source_stream(&source);
    CodeExtractor test_extractor;

    test_extractor.extractFromSourceFile(protocol_name, &source_stream, {findCommand("CC1")});
    ASSERT_EQ(test_extractor.getCommandFunctions().at(0).toStdString(), "");
    ASSERT_EQ(test_extractor.getUnknownPrivateFunctions().toStdString(), "");
}

// Regression: a user helper fn interleaved among the execute_ functions must be preserved (moved
// into the custom definitions section) instead of aborting extraction and silently dropping it
// together with every customization that follows it.
TEST(test_extractor, rust_interleaved_helper_preserved) {
    QString source = R"RUST(// --- Custom uses ---
use crate::foo::bar;
/// Command enum
pub enum CmdEnum { Sc2, Sc3 }
// --- Custom definitions ---
const ANSWER: u32 = 42;

fn execute_sc2() {
    custom_sc2_body();
}

/// A helper placed right next to its caller, between two execute_ functions.
fn decode_le_u32s(bytes: &[u8]) -> Vec<u32> {
    bytes.chunks_exact(4).map(|c| u32::from_le_bytes([c[0], c[1], c[2], c[3]])).collect()
}

fn execute_sc3() {
    custom_sc3_body();
}

fn execute_cmd(cmd_name: CmdEnum, cmd_payload: &CmdPayload) {
    custom_dispatch_body();
}
// --- Custom public functions ---
pub fn init_core(core: &mut LcsfCore) {
    custom_init_body();
}
)RUST";

    QTextStream stream(&source);
    RustExtractor test_extractor;
    ASSERT_TRUE(test_extractor.extractFromSourceFile(protocol_name, &stream, cmd_list));

    // The interleaved helper is preserved in the custom definitions section.
    QString defs = test_extractor.getCustomDefinitions();
    ASSERT_TRUE(defs.contains("const ANSWER: u32 = 42;"));
    ASSERT_TRUE(defs.contains("fn decode_le_u32s"));

    // execute_sc3 sits AFTER the helper: its body must still be captured (this is what used to
    // be lost). Search every command slot since indexing depends on the shared cmd_list order.
    QString allCmdFns = test_extractor.getCommandFunctions().join("\n");
    ASSERT_TRUE(allCmdFns.contains("custom_sc2_body();"));
    ASSERT_TRUE(allCmdFns.contains("custom_sc3_body();"));

    // execute_cmd (also after the helper) and the public functions survive too.
    ASSERT_TRUE(test_extractor.getExecuteCmdFunction().contains("custom_dispatch_body();"));
    ASSERT_TRUE(test_extractor.getCustomPublicFunctions().contains("custom_init_body();"));
}