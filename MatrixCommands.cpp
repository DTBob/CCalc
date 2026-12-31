// What the commands do with the matrices A to E, which follow the HP-15C.

#include "Command.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <utility>

namespace
{
    using Value = Calculator::Value;

    // The value of a row or column. As on the HP-15C, only the whole part of it counts.
    double wholePart(const Value& value)
    {
        return std::trunc(std::fabs(requireReal(value)));
    }

    void requireFinite(const Matrix& matrix)
    {
        if (!std::ranges::all_of(matrix.elements(), [](double element) { return std::isfinite(element); }))
            throw CalcError("result is infinite or too large");
    }

    // Only finite elements ever get into a matrix. Adding 0 turns -0 into 0.
    Matrix checked(Matrix matrix)
    {
        requireFinite(matrix);
        for (std::size_t row = 0; row < matrix.rows(); ++row)
        {
            for (std::size_t column = 0; column < matrix.columns(); ++column)
                matrix.set(row, column, matrix.at(row, column) + 0.0);
        }
        return matrix;
    }

    Matrix luForm(const Matrix& square)
    {
        Matrix lu = decomposed(square);
        requireFinite(lu);
        return lu;
    }

    Matrix negated(const Matrix& matrix)
    {
        Matrix result = matrix;
        for (std::size_t row = 0; row < matrix.rows(); ++row)
        {
            for (std::size_t column = 0; column < matrix.columns(); ++column)
                result.set(row, column, -matrix.at(row, column));
        }
        return result;
    }

    // Added to what a result comes from.
    std::string singularNote(const Matrix& lu)
    {
        return isSingular(lu) ? " (singular matrix, or very nearly)" : "";
    }
}

int Calculator::matrixIn(const Value& value)
{
    if (!value.isMatrix())
        throw CalcError("needs a matrix, such as rcl matrix a gives");
    return value.matrix();
}

// The matrix that a command names, or that is in the index register if it names that.
int Calculator::matrixOf(const Argument& argument) const
{
    if (argument.kind != Argument::Kind::Indirect && argument.index != IndexArgument.index)
        return argument.index;
    const Value& index = state_.registers[IndexRegister];
    if (!index.isMatrix())
        throw CalcError(std::format("i holds {}, and not a matrix", formatNumber(index)));
    return index.matrix();
}

// The matrix that sto a or sto (i) is about, or nothing if that is a register.
std::optional<int> Calculator::matrixInUse(const Argument& argument) const
{
    if (argument.kind == Argument::Kind::Letter && argument.index < MatrixCount && !state_.matrices[argument.index].isEmpty())
        return argument.index;
    if (argument.kind == Argument::Kind::Indirect && state_.registers[IndexRegister].isMatrix())
        return state_.registers[IndexRegister].matrix();
    return std::nullopt;
}

const Matrix& Calculator::sizedMatrix(int matrix) const
{
    if (state_.matrices[matrix].isEmpty())
        throw CalcError(std::format("matrix {0} has no size yet; 2 enter 3 dim {1} makes it 2 x 3", matrixName(matrix), static_cast<char>('a' + matrix)));
    return state_.matrices[matrix];
}

// Such as "A is 2 x 3".
std::string Calculator::describeMatrix(int matrix) const
{
    return std::format("{} is {} x {}", matrixName(matrix), state_.matrices[matrix].rows(), state_.matrices[matrix].columns());
}

// Such as "A is 2 x 3 and B is 3 x 1".
std::string Calculator::describeMatrices(int first, int second) const
{
    return first == second ? describeMatrix(first) : describeMatrix(first) + " and " + describeMatrix(second);
}

// The source says where the numbers come from and the advice what to do, for an error.
Calculator::Element Calculator::element(int matrix, const Value& row, const Value& column, std::string_view source, std::string_view advice) const
{
    const Matrix& all = sizedMatrix(matrix);
    const double rowNumber = wholePart(row);
    const double columnNumber = wholePart(column);
    if (rowNumber < 1.0 || columnNumber < 1.0 || rowNumber > static_cast<double>(all.rows()) || columnNumber > static_cast<double>(all.columns()))
        throw CalcError(std::format("{} row {} and column {}, but {}{}", source, formatNumber(rowNumber), formatNumber(columnNumber), describeMatrix(matrix), advice));
    return { matrix, static_cast<std::size_t>(rowNumber) - 1, static_cast<std::size_t>(columnNumber) - 1 };
}

// The one that registers 0 and 1 point to.
Calculator::Element Calculator::currentElement(int matrix) const
{
    return element(matrix, state_.registers[0], state_.registers[1], "registers 0 and 1 are for", " (matrix 1 makes both 1)");
}

// The one in row y and column x, which leave the stack.
Calculator::Element Calculator::popElement(const Argument& argument)
{
    const Value column = popValue();
    const Value row = popValue();
    return element(matrixOf(argument), row, column, "y and x are for", "");
}

double Calculator::elementAt(const Element& element) const
{
    return state_.matrices[element.matrix].at(element.row, element.column);
}

void Calculator::setElement(const Element& element, const Value& value)
{
    if (value.isMatrix())
        throw CalcError(std::format("x is a matrix; sto matrix {} copies all of it", static_cast<char>('a' + element.matrix)));
    if (value.number().imag() != 0.0)
        throw CalcError("the elements of a matrix are real numbers (perm and matrix 2 help with complex ones)");
    const double number = value.number().real() + 0.0;
    state_.matrices[element.matrix].set(element.row, element.column, number);
    if (depth_ == 0)
        matrixNote_ = std::format("{} {},{} = {}", matrixName(element.matrix), element.row + 1, element.column + 1, format(number));
}

// Goes on along the row and then to the next one. After the last element it goes back to the
// first, and returns false.
bool Calculator::goToNextElement(const Element& element)
{
    const Matrix& matrix = state_.matrices[element.matrix];
    const bool endsRow = element.column + 1 == matrix.columns();
    const bool endsAll = endsRow && element.row + 1 == matrix.rows();
    state_.registers[0] = static_cast<double>(endsAll ? 1 : element.row + (endsRow ? 2 : 1));
    state_.registers[1] = static_cast<double>(endsRow ? 1 : element.column + 2);
    return !endsAll;
}

// With (i), these can be about an ordinary register too, and then there is no next one.
bool Calculator::storeAndAdvance(const Argument& argument)
{
    if (argument.kind == Argument::Kind::Indirect && !matrixInUse(argument))
    {
        store(argument, top());
        return true;
    }
    const Element element = currentElement(matrixOf(argument));
    setElement(element, top());
    return goToNextElement(element);
}

bool Calculator::recallAndAdvance(const Argument& argument, const std::string& origin)
{
    if (argument.kind == Argument::Kind::Indirect && !matrixInUse(argument))
    {
        push(recall(argument), origin);
        return true;
    }
    const Element element = currentElement(matrixOf(argument));
    push(elementAt(element), std::format("{} ({},{})", origin, element.row + 1, element.column + 1));
    return goToNextElement(element);
}

// In USER mode, sto and rcl for a matrix become stou and rclu. A program keeps those, whether
// or not the matrix has a size when it is written.
Calculator::Step Calculator::inUserMode(Step step, bool isRecorded) const
{
    const std::string_view name = commandName(step);
    const bool isForMatrix = step.argument.kind == Argument::Kind::Indirect
        || (step.argument.kind == Argument::Kind::Letter && step.argument.index < MatrixCount);
    if ((name == "sto" || name == "rcl") && isForMatrix && (isRecorded || matrixInUse(step.argument)))
        step.command = find(name == "sto" ? "stou" : "rclu");
    return step;
}

void Calculator::setUserMode(bool on)
{
    if (model_ == Model::Financial)
        throw CalcError("the HP-12C has no USER mode; scientific goes to the HP-15C");
    userMode_ = on;
    matrixNote_ = on ? "USER is on: sto a and rcl a go from one element of matrix A to the next" : "USER is off";
}

// The rows are in y and the columns in x, and both stay there.
void Calculator::setMatrixSize(const Argument& argument)
{
    const int matrix = matrixOf(argument);
    const double rows = wholePart(state_.stack[state_.stack.size() - 2].value);
    const double columns = wholePart(top());
    if (std::max(rows, columns) > static_cast<double>(Matrix::MaxSize))
        throw CalcError(std::format("a matrix can have up to {0} rows and {0} columns", Matrix::MaxSize));
    Matrix& changed = state_.matrices[matrix];
    const bool isEmpty = rows == 0.0 || columns == 0.0;
    const std::size_t newRows = isEmpty ? 0 : static_cast<std::size_t>(rows);
    const std::size_t newColumns = isEmpty ? 0 : static_cast<std::size_t>(columns);
    if (newRows != changed.rows() || newColumns != changed.columns())
        changed = resized(changed, newRows, newColumns);
}

// Copies a whole matrix, or puts a number in all the elements.
void Calculator::copyToMatrix(int matrix, const Value& value)
{
    if (value.isMatrix())
    {
        state_.matrices[matrix] = sizedMatrix(value.matrix());
        return;
    }
    const double number = requireReal(value) + 0.0;
    Matrix filled(sizedMatrix(matrix).rows(), sizedMatrix(matrix).columns());
    for (std::size_t row = 0; row < filled.rows(); ++row)
    {
        for (std::size_t column = 0; column < filled.columns(); ++column)
            filled.set(row, column, number);
    }
    state_.matrices[matrix] = std::move(filled);
}

// How many values a command takes if it does something of its own with a matrix that is in x
// or y, or else 0.
std::size_t Calculator::matrixArity(const Command& command) const
{
    const std::vector<Entry>& stack = state_.stack;
    const bool isX = !stack.empty() && stack.back().value.isMatrix();
    const bool isY = stack.size() > 1 && stack[stack.size() - 2].value.isMatrix();
    if (!isX && !isY)
        return 0;
    const std::string_view name = command.name;
    if (name == "+" || name == "-" || name == "*" || name == "/")
        return 2;
    return isX && (name == "chs" || name == "inv" || name == "comb" || name == "perm") ? 1 : 0;
}

void Calculator::calculateWithMatrices(std::string_view name, const std::string& origin)
{
    if (name == "chs")
        changeMatrix(negated, origin);
    else if (name == "comb")
        changeMatrix(partitionedToPaired, origin);
    else if (name == "perm")
        changeMatrix(pairedToPartitioned, origin);
    else if (name == "inv")
        pushInverse(1.0, 1, origin);
    else if (const Value& y = state_.stack[state_.stack.size() - 2].value; name == "/" && !y.isMatrix())
        pushInverse(requireReal(y), 2, origin);
    else if (name == "*" && y.isMatrix() && top().isMatrix())
        multiplyMatrices(false, origin);
    else if (name == "/" && top().isMatrix())
        divideMatrices(origin);
    else
        combineElements(name.front(), origin);
}

// matrix 0 to matrix 9. In a program, matrix 7 and matrix 8 also tell whether x is a matrix.
bool Calculator::runMatrixFunction(int number, const std::string& origin)
{
    switch (number)
    {
    case 0:
        state_.matrices = {};
        break;
    case 1:
        state_.registers[0] = 1.0;
        state_.registers[1] = 1.0;
        break;
    case 2:
        changeMatrix(partitionedToExpanded, origin);
        break;
    case 3:
        changeMatrix(expandedToPartitioned, origin);
        break;
    case 4:
        changeMatrix(transposed, origin);
        break;
    case 5:
        multiplyMatrices(true, origin);
        break;
    case 6:
        subtractProduct(origin);
        break;
    case 7:
    case 8:
    {
        const Value x = top();
        if (x.isMatrix())
        {
            const Matrix& matrix = sizedMatrix(x.matrix());
            popValue();
            push(number == 7 ? rowNorm(matrix) : frobeniusNorm(matrix), origin);
        }
        state_.lastX = x;
        return x.isMatrix();
    }
    default:
        pushDeterminant(origin);
        break;
    }
    return true;
}

// Changes the matrix in x itself. It stays in x.
void Calculator::changeMatrix(Matrix (*change)(const Matrix&), const std::string& origin)
{
    const int x = matrixIn(top());
    const Matrix& matrix = sizedMatrix(x);
    if ((change == partitionedToPaired || change == partitionedToExpanded) && matrix.rows() % 2 != 0)
        throw CalcError(std::format("needs an even number of rows, the real parts above the imaginary ones, but {}", describeMatrix(x)));
    if ((change == pairedToPartitioned || change == expandedToPartitioned) && matrix.columns() % 2 != 0)
        throw CalcError(std::format("needs an even number of columns, but {}", describeMatrix(x)));
    Matrix changed = checked(change(matrix));
    if (std::max(changed.rows(), changed.columns()) > Matrix::MaxSize)
        throw CalcError(std::format("a matrix can have up to {0} rows and {0} columns", Matrix::MaxSize));
    state_.matrices[x] = std::move(changed);
    state_.stack.back().origin = origin;
}

// The matrix that results go to, if the operation can put it there.
int Calculator::resultApartFrom(int x, int y) const
{
    int other = 0;
    while (other == x || other == y)
        ++other;
    const int result = state_.resultMatrix;
    if (result == x || result == y)
        throw CalcError(std::format("the result cannot go to {}, which this needs; result {} sends it elsewhere", matrixName(result), static_cast<char>('a' + other)));
    return result;
}

// Puts a result in the result matrix, and that in place of the operands on the stack.
void Calculator::finishMatrix(Matrix result, std::size_t operands, const std::string& origin)
{
    result = checked(std::move(result));
    const Value x = top();
    for (std::size_t i = 0; i < operands; ++i)
        popValue();
    push(Value::ofMatrix(state_.resultMatrix), origin);
    state_.matrices[state_.resultMatrix] = std::move(result);
    state_.lastX = x;
}

// Works out yx, or the same with y transposed.
void Calculator::multiplyMatrices(bool transposeY, const std::string& origin)
{
    const int x = matrixIn(top());
    const int y = matrixIn(state_.stack[state_.stack.size() - 2].value);
    const Matrix& right = sizedMatrix(x);
    const Matrix left = transposeY ? transposed(sizedMatrix(y)) : sizedMatrix(y);
    if (left.columns() != right.rows())
        throw CalcError(std::format("{} needs as many {} as {} has rows, but {}", matrixName(y), transposeY ? "rows" : "columns", matrixName(x), describeMatrices(y, x)));
    resultApartFrom(x, y);
    finishMatrix(product(left, right), 2, origin);
}

// Takes yx away from the result matrix.
void Calculator::subtractProduct(const std::string& origin)
{
    const int x = matrixIn(top());
    const int y = matrixIn(state_.stack[state_.stack.size() - 2].value);
    const Matrix& right = sizedMatrix(x);
    const Matrix& left = sizedMatrix(y);
    const int result = resultApartFrom(x, y);
    const Matrix& from = sizedMatrix(result);
    if (left.columns() != right.rows() || from.rows() != left.rows() || from.columns() != right.columns())
        throw CalcError(std::format("{0} times {1} cannot be taken from {2}, as {3}, and {4}", matrixName(y), matrixName(x), matrixName(result), describeMatrices(y, x), describeMatrix(result)));
    finishMatrix(residual(from, left, right), 2, origin);
}

// Solves x times the result = y. As on the HP-15C, the matrix in x changes to its LU form, so
// that doing the same with another y is quicker.
void Calculator::divideMatrices(const std::string& origin)
{
    const int x = matrixIn(top());
    const int y = matrixIn(state_.stack[state_.stack.size() - 2].value);
    const Matrix& divisor = sizedMatrix(x);
    const Matrix& dividend = sizedMatrix(y);
    if (!divisor.isSquare() || dividend.rows() != divisor.rows())
        throw CalcError(std::format("{} has to be square, with as many rows as {}, but {}", matrixName(x), matrixName(y), describeMatrices(x, y)));
    resultApartFrom(x, x);
    Matrix lu = luForm(divisor);
    finishMatrix(solution(lu, dividend), 2, origin + singularNote(lu));
    state_.matrices[x] = std::move(lu);
}

// Works on each element separately. One of the operands can be a number.
void Calculator::combineElements(char operation, const std::string& origin)
{
    const Value x = top();
    const Value y = state_.stack[state_.stack.size() - 2].value;
    const Matrix& shape = sizedMatrix(matrixIn(y.isMatrix() ? y : x));
    if (x.isMatrix() && y.isMatrix())
    {
        const Matrix& other = sizedMatrix(x.matrix());
        if (other.rows() != shape.rows() || other.columns() != shape.columns())
            throw CalcError(std::format("needs two matrices of the same size, but {}", describeMatrices(y.matrix(), x.matrix())));
    }
    const double numberX = x.isMatrix() ? 0.0 : requireReal(x);
    const double numberY = y.isMatrix() ? 0.0 : requireReal(y);
    if (operation == '/' && numberX == 0.0)
        throw CalcError("division by zero");

    Matrix result(shape.rows(), shape.columns());
    for (std::size_t row = 0; row < result.rows(); ++row)
    {
        for (std::size_t column = 0; column < result.columns(); ++column)
        {
            const double left = y.isMatrix() ? state_.matrices[y.matrix()].at(row, column) : numberY;
            const double right = x.isMatrix() ? state_.matrices[x.matrix()].at(row, column) : numberX;
            result.set(row, column, operation == '+' ? left + right : operation == '-' ? left - right : operation == '*' ? left * right : left / right);
        }
    }
    finishMatrix(std::move(result), 2, origin);
}

// The inverse of the matrix in x, times a factor.
void Calculator::pushInverse(double factor, std::size_t operands, const std::string& origin)
{
    const int x = matrixIn(top());
    const Matrix& matrix = sizedMatrix(x);
    if (!matrix.isSquare())
        throw CalcError(std::format("only a square matrix has an inverse, but {}", describeMatrix(x)));
    const Matrix lu = luForm(matrix);
    Matrix unit = identity(matrix.rows());
    for (std::size_t i = 0; i < unit.rows(); ++i)
        unit.set(i, i, factor);
    finishMatrix(solution(lu, unit), operands, origin + singularNote(lu));
}

// The LU form that the determinant comes from goes to the result matrix.
void Calculator::pushDeterminant(const std::string& origin)
{
    const Value x = top();
    const Matrix& matrix = sizedMatrix(matrixIn(x));
    if (!matrix.isSquare())
        throw CalcError(std::format("only a square matrix has a determinant, but {}", describeMatrix(x.matrix())));
    Matrix lu = luForm(matrix);
    popValue();
    push(determinant(lu), origin + singularNote(lu));
    state_.matrices[state_.resultMatrix] = std::move(lu);
    state_.lastX = x;
}

// The rows below each other, in parts if they are too long for a line.
std::string Calculator::matrixText(int matrix) const
{
    constexpr std::size_t LineWidth = 72;
    const Matrix& shown = state_.matrices[matrix];
    std::vector<std::vector<std::string>> cells(shown.columns());
    std::vector<std::size_t> widths(shown.columns());
    for (std::size_t column = 0; column < shown.columns(); ++column)
    {
        for (std::size_t row = 0; row < shown.rows(); ++row)
        {
            cells[column].push_back(format(shown.at(row, column)));
            widths[column] = std::max(widths[column], cells[column].back().size() + 3);
        }
    }

    std::string text;
    for (std::size_t begin = 0, end = 0; begin < shown.columns(); begin = end)
    {
        std::size_t width = 0;
        for (; end < shown.columns() && (end == begin || width + widths[end] <= LineWidth); ++end)
            width += widths[end];
        if (end - begin < shown.columns())
            text += end - begin == 1 ? std::format("      column {}\n", end) : std::format("      columns {} to {}\n", begin + 1, end);
        for (std::size_t row = 0; row < shown.rows(); ++row)
        {
            text += "   ";
            for (std::size_t column = begin; column < end; ++column)
                text += std::format("{:>{}}", cells[column][row], widths[column]);
            text += '\n';
        }
    }
    return text;
}

// For the file that keeps it: "2 x 3: 1 2 3 4 5 6". In LU form, the rows that changed places
// come before the colon, as in "2 x 2 lu 2 2: 4 3 0.5 1".
std::string Calculator::storedMatrix(const Matrix& matrix)
{
    std::string text = std::format("{} x {}", matrix.rows(), matrix.columns());
    if (matrix.isDecomposed())
        text += " lu";
    for (const std::size_t row : matrix.exchanges())
        text += std::format(" {}", row + 1);
    text += ':';
    for (const double element : matrix.elements())
        text += std::format(" {}", element);
    return text;
}

// Returns false if the text is not a matrix.
bool Calculator::readMatrix(std::string_view text, Matrix& matrix)
{
    const auto readNumber = [&](auto& number)
    {
        text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
        text.remove_prefix(end - text.data());
        return error == std::errc();
    };
    const auto skip = [&](std::string_view word)
    {
        const bool isThere = text.starts_with(word);
        text.remove_prefix(isThere ? word.size() : 0);
        return isThere;
    };

    std::size_t rows = 0;
    std::size_t columns = 0;
    if (!readNumber(rows) || !skip(" x") || !readNumber(columns) || rows < 1 || columns < 1 || std::max(rows, columns) > Matrix::MaxSize)
        return false;
    std::vector<std::size_t> exchanges;
    if (skip(" lu"))
    {
        exchanges.resize(rows);
        for (std::size_t i = 0; i < rows; ++i)
        {
            if (!readNumber(exchanges[i]) || exchanges[i] <= i || exchanges[i] > rows)
                return false;
            --exchanges[i];
        }
        if (rows != columns)
            return false;
    }
    if (!skip(":"))
        return false;

    Matrix result(rows, columns);
    for (std::size_t i = 0; i < rows * columns; ++i)
    {
        double element = 0.0;
        if (!readNumber(element) || !std::isfinite(element))
            return false;
        result.set(i / columns, i % columns, element);
    }
    if (!text.empty())
        return false;
    if (!exchanges.empty())
        result.setDecomposed(std::move(exchanges));
    matrix = std::move(result);
    return true;
}
