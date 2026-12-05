// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "NumberBoxParser.h"
#include "Utils.h"
#include <optional>

static constexpr wstring_view c_numberBoxOperators{ L"+-*/^"sv };

// Returns list of MathTokens from expression input string. If there are any parsing errors, it returns an empty vector.
std::vector<MathToken> NumberBoxParser::GetTokens(std::wstring_view input, const winrt::INumberParser& numberParser)
{
    auto tokens = std::vector<MathToken>();
    input = input.substr(0, input.find(L'\0'));
    // Keep suffixes as views and compile the fixed pattern at most once per expression.
    std::optional<std::wregex> numberPattern;

    bool expectNumber = true;
    while (!input.empty())
    {
        // Skip spaces
        const auto nextChar = input[0];
        if (nextChar != L' ')
        {
            if (expectNumber)
            {
                if (nextChar == '(')
                {
                    // Open parens are also acceptable, but don't change the next expected token type.
                    tokens.push_back(MathToken(MathTokenType::Parenthesis, nextChar));
                }
                else
                {
                    if (!numberPattern)
                    {
                        numberPattern.emplace(L"^-?([^-+/*\\(\\)\\^\\s]+)");
                    }
                    const auto [value, charLength] = GetNextNumber(input, numberParser, *numberPattern);

                    if (charLength > 0)
                    {
                        tokens.push_back(MathToken(MathTokenType::Numeric, value));
                        input.remove_prefix(charLength - 1); // advance the end of the token
                        expectNumber = false; // next token should be an operator
                    }
                    else
                    {
                        // Error case -- next token is not a number
                        return {};
                    }
                }
            }
            else
            {
                if (c_numberBoxOperators.find(nextChar) != std::wstring::npos)
                {
                    tokens.push_back(MathToken(MathTokenType::Operator, nextChar));
                    expectNumber = true; // next token should be a number
                }
                else if (nextChar == ')')
                {
                    // Closed parens are also acceptable, but don't change the next expected token type.
                    tokens.push_back(MathToken(MathTokenType::Parenthesis, nextChar));
                }
                else
                {
                    // Error case -- could not evaluate part of the expression
                    return {};
                }
            }
        }

        input.remove_prefix(1);
    }

    return tokens;
}

// Attempts to parse a number from the beginning of the given input string. Returns the character size of the matched string.
std::tuple<double, size_t> NumberBoxParser::GetNextNumber(std::wstring_view input, const winrt::INumberParser& numberParser,
    const std::wregex& numberPattern)
{
    // Attempt to parse anything before an operator or space as a number
    std::match_results<std::wstring_view::const_iterator> match;
    if (std::regex_search(input.cbegin(), input.cend(), match, numberPattern))
    {
        // Might be a number
        const auto matchLength = static_cast<size_t>(match[0].length());
        const auto parsedNum = numberParser.ParseDouble(winrt::hstring{ input.substr(0, matchLength) });

        if (parsedNum)
        {
            // Parsing was successful
            return { parsedNum.Value(), matchLength };
        }
    }

    return { std::numeric_limits<double>::quiet_NaN(), 0 };
}

int constexpr NumberBoxParser::GetPrecedenceValue(wchar_t c)
{
    int opPrecedence = 0;
    if (c == L'*' || c == L'/')
    {
        opPrecedence = 1;
    }
    else if (c == L'^')
    {
        opPrecedence = 2;
    }

    return opPrecedence;
}

// Converts a list of tokens from infix format (e.g. "3 + 5") to postfix (e.g. "3 5 +")
std::vector<MathToken> NumberBoxParser::ConvertInfixToPostfix(const std::vector<MathToken>& infixTokens)
{
    std::vector<MathToken> postfixTokens;
    std::stack<MathToken> operatorStack;

    for (auto const& token : infixTokens)
    {
        if (token.Type == MathTokenType::Numeric)
        {
            postfixTokens.push_back(token);
        }
        else if (token.Type == MathTokenType::Operator)
        {
            while (!operatorStack.empty())
            {
                const auto& top = operatorStack.top();
                if (top.Type != MathTokenType::Parenthesis && (GetPrecedenceValue(top.Char) >= GetPrecedenceValue(token.Char)))
                {
                    postfixTokens.push_back(operatorStack.top());
                    operatorStack.pop();
                }
                else
                {
                    break;
                }
            }
            operatorStack.push(token);
        }
        else if (token.Type == MathTokenType::Parenthesis)
        {
            if (token.Char == L'(')
            {
                operatorStack.push(token);
            }
            else
            {
                while (!operatorStack.empty() && operatorStack.top().Char != L'(')
                {
                    // Pop operators onto output until we reach a left paren
                    postfixTokens.push_back(operatorStack.top());
                    operatorStack.pop();
                }

                if (operatorStack.empty())
                {
                    // Broken parenthesis
                    return {};
                }

                // Pop left paren and discard
                operatorStack.pop();
            }
        }
    }

    // Pop all remaining operators.
    while (!operatorStack.empty())
    {
        if (operatorStack.top().Type == MathTokenType::Parenthesis)
        {
            // Broken parenthesis
            return {};
        }

        postfixTokens.push_back(operatorStack.top());
        operatorStack.pop();
    }

    return postfixTokens;
}

winrt::IReference<double> NumberBoxParser::ComputePostfixExpression(const std::vector<MathToken>& tokens)
{
    std::stack<double> stack;

    for (auto const& token : tokens)
    {
        if (token.Type == MathTokenType::Operator)
        {
            // There has to be at least two values on the stack to apply
            if (stack.size() < 2)
            {
                return nullptr;
            }

            const auto op1 = stack.top();
            stack.pop();

            const auto op2 = stack.top();
            stack.pop();

            double result;

            switch (token.Char)
            {
                case L'-':
                    result = op2 - op1;
                    break;

                case L'+':
                    result = op1 + op2;
                    break;

                case L'*':
                    result = op1 * op2;
                    break;

                case L'/':
                    if (op1 == 0)
                    {
                        // divide by zero
                        return std::numeric_limits<double>::quiet_NaN();
                    }
                    else
                    {
                        result = op2 / op1;
                    }
                    break;

                case L'^':
                    result = std::pow(op2, op1);
                    break;

                default:
                    return nullptr;
            }

            stack.push(result);
        }
        else if (token.Type == MathTokenType::Numeric)
        {
            stack.push(token.Value);
        }
    }

    // If there is more than one number on the stack, we didn't have enough operations, which is also an error.
    if (stack.size() != 1)
    {
        return nullptr;
    }

    return stack.top();
}

winrt::IReference<double> NumberBoxParser::Compute(const std::wstring_view expr, const winrt::INumberParser& numberParser)
{
    // Tokenize the input string
    auto tokens = GetTokens(expr, numberParser);
    if (tokens.size() > 0)
    {
        // Rearrange to postfix notation
        auto postfixTokens = ConvertInfixToPostfix(tokens);
        if (postfixTokens.size() > 0)
        {
            // Compute expression
            return ComputePostfixExpression(postfixTokens);
        }
    }

    return nullptr;
}
