#include "Matrix.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace
{
    // Adds up products as if with twice the digits, so that little is lost when they
    // nearly cancel out. The HP-15C uses extra digits here too.
    class Sum
    {
    public:
        explicit Sum(double start = 0.0) : total_(start) {}

        void add(double a, double b)
        {
            const double product = a * b;
            const double before = total_;
            total_ += product;
            const double added = total_ - before;
            rest_ += (before - (total_ - added)) + (product - added) + std::fma(a, b, -product);
        }

        double value() const { return std::isfinite(total_) ? total_ + rest_ : total_; }

    private:
        double total_;
        double rest_ = 0.0;  // what did not fit in the total
    };

    // What to divide by in one column of the LU form. If that is 0, it is a number too small
    // to matter next to the rest of the column.
    double pivot(const Matrix& lu, std::size_t column)
    {
        if (const double value = lu.at(column, column); value != 0.0)
            return value;
        double largest = 0.0;
        for (std::size_t row = 0; row < column; ++row)
            largest = std::max(largest, std::fabs(lu.at(row, column)));
        return largest == 0.0 ? 1e-99 : largest * std::numeric_limits<double>::epsilon();
    }
}

void Matrix::set(std::size_t row, std::size_t column, double value)
{
    elements_[row * columns_ + column] = value;
    exchanges_.clear();
}

Matrix resized(const Matrix& matrix, std::size_t rows, std::size_t columns)
{
    Matrix result(rows, columns);
    const std::size_t kept = std::min(matrix.elements().size(), rows * columns);
    for (std::size_t i = 0; i < kept; ++i)
        result.set(i / columns, i % columns, matrix.elements()[i]);
    return result;
}

Matrix identity(std::size_t size)
{
    Matrix result(size, size);
    for (std::size_t i = 0; i < size; ++i)
        result.set(i, i, 1.0);
    return result;
}

Matrix transposed(const Matrix& matrix)
{
    Matrix result(matrix.columns(), matrix.rows());
    for (std::size_t row = 0; row < matrix.rows(); ++row)
    {
        for (std::size_t column = 0; column < matrix.columns(); ++column)
            result.set(column, row, matrix.at(row, column));
    }
    return result;
}

Matrix product(const Matrix& y, const Matrix& x)
{
    Matrix result(y.rows(), x.columns());
    for (std::size_t row = 0; row < y.rows(); ++row)
    {
        for (std::size_t column = 0; column < x.columns(); ++column)
        {
            Sum sum;
            for (std::size_t i = 0; i < x.rows(); ++i)
                sum.add(y.at(row, i), x.at(i, column));
            result.set(row, column, sum.value());
        }
    }
    return result;
}

Matrix residual(const Matrix& r, const Matrix& y, const Matrix& x)
{
    Matrix result(r.rows(), r.columns());
    for (std::size_t row = 0; row < r.rows(); ++row)
    {
        for (std::size_t column = 0; column < r.columns(); ++column)
        {
            Sum sum(r.at(row, column));
            for (std::size_t i = 0; i < x.rows(); ++i)
                sum.add(-y.at(row, i), x.at(i, column));
            result.set(row, column, sum.value());
        }
    }
    return result;
}

// Column by column, always dividing by the largest element that is left in it.
Matrix decomposed(const Matrix& square)
{
    if (square.isDecomposed())
        return square;

    Matrix lu = square;
    const std::size_t size = lu.rows();
    std::vector<std::size_t> exchanges(size);
    for (std::size_t column = 0; column < size; ++column)
    {
        for (std::size_t row = 0; row < size; ++row)
        {
            Sum sum(lu.at(row, column));
            for (std::size_t i = 0; i < std::min(row, column); ++i)
                sum.add(-lu.at(row, i), lu.at(i, column));
            lu.set(row, column, sum.value());
        }

        std::size_t largest = column;
        for (std::size_t row = column + 1; row < size; ++row)
        {
            if (std::fabs(lu.at(row, column)) > std::fabs(lu.at(largest, column)))
                largest = row;
        }
        exchanges[column] = largest;
        for (std::size_t i = 0; largest != column && i < size; ++i)
        {
            const double moved = lu.at(column, i);
            lu.set(column, i, lu.at(largest, i));
            lu.set(largest, i, moved);
        }

        if (const double divisor = lu.at(column, column); divisor != 0.0)
        {
            for (std::size_t row = column + 1; row < size; ++row)
                lu.set(row, column, lu.at(row, column) / divisor + 0.0);  // and not -0
        }
    }
    lu.setDecomposed(std::move(exchanges));
    return lu;
}

bool isSingular(const Matrix& lu)
{
    for (std::size_t i = 0; i < lu.rows(); ++i)
    {
        // What was subtracted to get this pivot, which may have left no correct digits.
        double subtracted = 0.0;
        for (std::size_t k = 0; k < i; ++k)
            subtracted += std::fabs(lu.at(i, k) * lu.at(k, i));
        if (std::fabs(lu.at(i, i)) <= subtracted * static_cast<double>(i) * std::numeric_limits<double>::epsilon())
            return true;
    }
    return false;
}

double determinant(const Matrix& lu)
{
    // The exponent is separate, as the product can go out of range on the way.
    double result = 1.0;
    int exponent = 0;
    for (std::size_t i = 0; i < lu.rows(); ++i)
    {
        int more = 0;
        result = std::frexp(result * lu.at(i, i), &more);
        exponent += more;
        if (lu.exchanges()[i] != i)
            result = -result;
    }
    return std::ldexp(result, exponent);
}

Matrix solution(const Matrix& lu, const Matrix& b)
{
    Matrix x = b;
    const std::size_t size = lu.rows();
    for (std::size_t column = 0; column < b.columns(); ++column)
    {
        for (std::size_t row = 0; row < size; ++row)
        {
            const double moved = x.at(row, column);
            x.set(row, column, x.at(lu.exchanges()[row], column));
            x.set(lu.exchanges()[row], column, moved);
        }
        for (std::size_t row = 0; row < size; ++row)
        {
            Sum sum(x.at(row, column));
            for (std::size_t i = 0; i < row; ++i)
                sum.add(-lu.at(row, i), x.at(i, column));
            x.set(row, column, sum.value());
        }
        for (std::size_t row = size; row-- > 0;)
        {
            Sum sum(x.at(row, column));
            for (std::size_t i = row + 1; i < size; ++i)
                sum.add(-lu.at(row, i), x.at(i, column));
            x.set(row, column, sum.value() / pivot(lu, row));
        }
    }
    return x;
}

double rowNorm(const Matrix& matrix)
{
    double largest = 0.0;
    for (std::size_t row = 0; row < matrix.rows(); ++row)
    {
        Sum sum;
        for (std::size_t column = 0; column < matrix.columns(); ++column)
            sum.add(std::fabs(matrix.at(row, column)), 1.0);
        largest = std::max(largest, sum.value());
    }
    return largest;
}

double frobeniusNorm(const Matrix& matrix)
{
    double largest = 0.0;
    for (const double element : matrix.elements())
        largest = std::max(largest, std::fabs(element));
    if (largest == 0.0)
        return 0.0;

    // Dividing by a power of 2 loses nothing, and keeps the squares in range.
    const int exponent = std::ilogb(largest);
    Sum squares;
    for (const double element : matrix.elements())
    {
        const double scaled = std::ldexp(element, -exponent);
        squares.add(scaled, scaled);
    }
    return std::ldexp(std::sqrt(squares.value()), exponent);
}

Matrix pairedToPartitioned(const Matrix& matrix)
{
    const std::size_t rows = matrix.rows();
    Matrix result(rows * 2, matrix.columns() / 2);
    for (std::size_t row = 0; row < rows; ++row)
    {
        for (std::size_t column = 0; column < result.columns(); ++column)
        {
            result.set(row, column, matrix.at(row, column * 2));
            result.set(rows + row, column, matrix.at(row, column * 2 + 1));
        }
    }
    return result;
}

Matrix partitionedToPaired(const Matrix& matrix)
{
    const std::size_t rows = matrix.rows() / 2;
    Matrix result(rows, matrix.columns() * 2);
    for (std::size_t row = 0; row < rows; ++row)
    {
        for (std::size_t column = 0; column < matrix.columns(); ++column)
        {
            result.set(row, column * 2, matrix.at(row, column));
            result.set(row, column * 2 + 1, matrix.at(rows + row, column));
        }
    }
    return result;
}

Matrix partitionedToExpanded(const Matrix& matrix)
{
    const std::size_t rows = matrix.rows() / 2;
    const std::size_t columns = matrix.columns();
    Matrix result(rows * 2, columns * 2);
    for (std::size_t row = 0; row < rows; ++row)
    {
        for (std::size_t column = 0; column < columns; ++column)
        {
            const double real = matrix.at(row, column);
            const double imaginary = matrix.at(rows + row, column);
            result.set(row, column, real);
            result.set(row, columns + column, 0.0 - imaginary);  // and not -0
            result.set(rows + row, column, imaginary);
            result.set(rows + row, columns + column, real);
        }
    }
    return result;
}

Matrix expandedToPartitioned(const Matrix& matrix)
{
    Matrix result(matrix.rows(), matrix.columns() / 2);
    for (std::size_t row = 0; row < matrix.rows(); ++row)
    {
        for (std::size_t column = 0; column < result.columns(); ++column)
            result.set(row, column, matrix.at(row, column));
    }
    return result;
}
