/**
 * \file codeextractor.c
 * \brief Code extractor module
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

#include "codeextractor.h"

CodeExtractor::CodeExtractor() {
    this->m_extractionComplete = false;
    this->m_state = EXTRACT_INCLUDES;
    this->m_unknownIncludes = QString();
    this->m_unknownDefinitions = QString();
    this->m_unknownPrivateFunctions = QString();
    this->m_unknownPublicFunctions = QString();
    this->m_unknownPublicFunctionsHeaders = QString();
    this->m_commandFunctions = QStringList();
}

void CodeExtractor::extractIncludes(QTextStream *pInStream) {
    while (!pInStream->atEnd()) {
        QString currentLine = pInStream->readLine();
        this->m_unknownIncludes.append(currentLine + "\n");

        if (currentLine.contains("Definitions")) {
            this->m_state = EXTRACT_DEFINITIONS;
            break;
        }
    }
}

void CodeExtractor::extractDefinitions(QString protocolName, QTextStream *pInStream, QList<Command *> cmdList) {
    while (!pInStream->atEnd()) {
        QString currentLine = pInStream->readLine();
        // Prototype of a command no longer in the description: dropped, like its handler
        QString name = this->handlerName(protocolName, currentLine);
        bool isRemovedHandler = !name.isEmpty() && (this->commandIdx(name, cmdList) < 0);
        if (!isRemovedHandler) {
            this->m_unknownDefinitions.append(currentLine + "\n");
        }

        if (currentLine.contains("Private Functions")) {
            this->m_state = EXTRACT_PRIVATE_FUNCTIONS;
            break;
        }
    }
}

void CodeExtractor::extractPrivateFunctions(QString protocolName, QTextStream *pInStream, QList<Command *> cmdList) {
    for (int idx = 0; idx < cmdList.size(); idx++) {
        this->m_commandFunctions.append("");
    }
    while (!pInStream->atEnd()) {
        QString currentLine = pInStream->readLine();
        bool functionFinished = false;
        bool functionBegan = false;
        bool isCommandFunction = false;
        QString functionBuffer = "";
        int bracketCounter = 0;
        int cmdIdx = -1;

        if (currentLine.trimmed().compare("") == 0) {
            continue;
        }
        while (!pInStream->atEnd() && !functionFinished) {
            functionBuffer.append(currentLine + "\n");

            if (currentLine.contains("Public Functions")) {
                functionBuffer = "";
                isCommandFunction = false;
                this->m_state = EXTRACT_PUBLIC_FUNCTIONS;
                break;
            }
            QString name = this->handlerName(protocolName, currentLine);
            if (!name.isEmpty()) {
                isCommandFunction = true;
                cmdIdx = this->commandIdx(name, cmdList);
            }
            for (QChar ch : currentLine) {
                if (ch == '{') {
                    if (bracketCounter == 0) {
                        functionBegan = true;
                    }
                    bracketCounter++;
                } else if (ch == '}') {
                    bracketCounter--;
                }
            }
            if ((bracketCounter == 0) && functionBegan) {
                functionFinished = true;
                break;
            } else if (bracketCounter < 0) {
                qDebug() << "Error: Negative bracket number!";
                functionBuffer = "";
                return;
            }
            currentLine = pInStream->readLine();
        }
        if (isCommandFunction && (cmdIdx >= 0)) {
            this->m_commandFunctions.replace(cmdIdx, functionBuffer + "\n");
        } else if (isCommandFunction) {
            // Handler of a command no longer in the description: dropped, as the Rust extractor does
            continue;
        } else if (functionBuffer.compare("") != 0) {
            this->m_unknownPrivateFunctions.append(functionBuffer + "\n");
        } else {
            break;
        }
    }
}

void CodeExtractor::extractDefaultCommandHandler(QTextStream *pInStream) {
    this->m_defaultCommandHandler = "";
    int bracketCounter = 1;
    bool functionBegan = false;

    while (!pInStream->atEnd()) {
        QString currentLine = pInStream->readLine();

        for (QChar ch : currentLine) {
            if (ch == '{') {
                if (bracketCounter == 0) {
                    functionBegan = true;
                }
                bracketCounter++;
            } else if (ch == '}') {
                bracketCounter--;
            }
        }
        if ((bracketCounter <= 0) && functionBegan) {
            return;
        }
        if (currentLine.contains("default:")) {
            while (!pInStream->atEnd()) {
                currentLine = pInStream->readLine();

                if (currentLine.contains("}")) {
                    break;
                } else {
                    this->m_defaultCommandHandler.append(currentLine + "\n");
                }
            }
        }
    }
}

void CodeExtractor::extractPublicFunctions(QString protocolName, QTextStream *pInStream) {
    while (!pInStream->atEnd()) {
        QString currentLine = pInStream->readLine();
        bool functionFinished = false;
        bool functionBegan = false;
        QString functionBuffer = "";
        int bracketCounter = 0;

        if (currentLine.trimmed().compare("") == 0) {
            continue;
        }
        while (!pInStream->atEnd() && !functionFinished) {
            if (currentLine.contains(protocolName + "_MainExecute") && !currentLine.contains("\\fn")) {
                this->extractDefaultCommandHandler(pInStream);
                functionBuffer = "";
                break;
            } else {
                functionBuffer.append(currentLine + "\n");

                for (QChar ch : currentLine) {
                    if (ch == '{') {
                        if (bracketCounter == 0) {
                            functionBegan = true;
                        }
                        bracketCounter++;
                    } else if (ch == '}') {
                        bracketCounter--;
                    }
                }
            }
            if ((bracketCounter == 0) && functionBegan) {
                functionFinished = true;
                break;
            } else if (bracketCounter < 0) {
                qDebug() << "Error: Negative bracket number!";
                functionBuffer = "";
                return;
            }
            currentLine = pInStream->readLine();
        }
        if (functionBuffer.compare("") != 0) {
            this->extractPublicFunctionHeader(functionBuffer);
            this->m_unknownPublicFunctions.append(functionBuffer + "\n");
        }
    }
    this->m_state = EXTRACT_END;
}

// Name of the command handler a line declares or defines ("static bool <protocol>Execute<name>("), empty if none
QString CodeExtractor::handlerName(QString protocolName, QString line) {
    QRegularExpression handlerRegex(
        "^static\\s+bool\\s+" + QRegularExpression::escape(protocolName) + "Execute(\\w+)\\s*\\(");
    QRegularExpressionMatch match = handlerRegex.match(line);
    return match.hasMatch() ? match.captured(1) : QString();
}

// Index of the command named name in cmdList, -1 if the description has none
int CodeExtractor::commandIdx(QString name, QList<Command *> cmdList) {
    for (int idx = 0; idx < cmdList.size(); idx++) {
        if (cmdList.at(idx)->getName() == name) {
            return idx;
        }
    }
    return -1;
}

bool CodeExtractor::isHeader(QString text) {
    QString trText = text.trimmed();
    if (trText.size() <= 2) {
        return true;
    }
    QChar firstCh = trText.at(0);
    return ((firstCh == '*') || (firstCh == '/'));
}

void CodeExtractor::extractPublicFunctionHeader(QString functionBuffer) {
    QStringList functionLinesBuffer = functionBuffer.split("\n");
    QString functionHeaderBuffer = QString();
    bool isHeaderStarted = false;
    bool isHeaderFinished = false;

    for (int i = 0; i < functionLinesBuffer.size(); i++) {
        QString currentLine = functionLinesBuffer.at(i);

        if (!isHeader(currentLine) && (!isHeaderStarted || (isHeaderStarted && isHeaderFinished))) {
            isHeaderStarted = false;
            isHeaderFinished = false;
            // Accumulate the (possibly multi-line) signature up to the body's opening brace, then emit it as one
            // declaration. A wrapped prototype would otherwise be truncated at its first line (left dangling on a ',').
            QString signature = QString();
            while (true) {
                QString sigLine = currentLine;
                int bracePos = sigLine.indexOf('{');
                if (bracePos >= 0) {
                    sigLine = sigLine.left(bracePos);
                }
                if (!signature.isEmpty()) {
                    signature.append(" ");
                }
                signature.append(sigLine.trimmed());
                if ((bracePos >= 0) || (i + 1 >= functionLinesBuffer.size())) {
                    break;
                }
                currentLine = functionLinesBuffer.at(++i);
            }
            functionHeaderBuffer.append(signature.trimmed() + ";\n\n");
            this->m_unknownPublicFunctionsHeaders.append(functionHeaderBuffer);
            break;
        } else if (currentLine.contains("/*")) {
            isHeaderStarted = true;
        }
        if (currentLine.contains("*/") && isHeaderStarted) {
            isHeaderFinished = true;
        }
        functionHeaderBuffer.append(currentLine + "\n");
    }
}

bool CodeExtractor::extractFromSourceFile(QString protocolName, QTextStream *pInStream, QList<Command *> cmdList) {
    if (pInStream == nullptr) {
        return false;
    }
    while ((!pInStream->atEnd()) && (this->m_state != EXTRACT_END)) {
        switch (this->m_state) {
            case EXTRACT_INCLUDES:
                this->extractIncludes(pInStream);
                break;

            case EXTRACT_DEFINITIONS:
                this->extractDefinitions(protocolName, pInStream, cmdList);
                break;

            case EXTRACT_PRIVATE_FUNCTIONS:
                this->extractPrivateFunctions(protocolName, pInStream, cmdList);
                break;

            case EXTRACT_PUBLIC_FUNCTIONS:
                this->extractPublicFunctions(protocolName, pInStream);
                break;

            case EXTRACT_END:
                break;
        }
    }
    this->m_extractionComplete = true;
    return true;
}

bool CodeExtractor::getExtractionComplete() {
    return this->m_extractionComplete;
}
QString CodeExtractor::getUnknownIncludes() {
    return this->m_unknownIncludes;
}
QString CodeExtractor::getUnknownDefinitions() {
    return this->m_unknownDefinitions;
}
QString CodeExtractor::getUnknownPrivateFunctions() {
    return this->m_unknownPrivateFunctions;
}
QStringList CodeExtractor::getCommandFunctions() {
    return this->m_commandFunctions;
}
QString CodeExtractor::getUnknownPublicFunctions() {
    return this->m_unknownPublicFunctions;
}
QString CodeExtractor::getUnknownPublicFunctionsHeaders() {
    return this->m_unknownPublicFunctionsHeaders;
}
QString CodeExtractor::getDefaultCommandHandler() {
    return this->m_defaultCommandHandler;
}
