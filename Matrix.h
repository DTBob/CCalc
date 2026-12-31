#pragma once

#include <cstddef>
#include <utility>
#include <vector>

// A matrix of real numbers. Rows and columns count from 0 here.
class Matrix
{
public:
    static constexpr std::size_t MaxSize = 100;  // the most rows, and the most columns

    Matrix() = default;
    Matrix(std::size_t rows, std::size_t columns) : rows_(rows), columns_(columns), elements_(rows * columns) {}

    std::size_t rows() const { return rows_; }
    std::size_t columns() const { return columns_; }
    bool isEmpty() const { return elements_.empty(); }
    bool isSquare() const { return rows_ == columns_; }

    double at(std::size_t row, std::size_t column) const { return elements_[row * columns_ + column]; }

    // Changing an element of a matrix in LU form makes it an ordinary matrix.
    void set(std::size_t row, std::size_t column, double value);

    // Row by row.
    const std::vector<double>& elements() const { return elements_; }

    // The LU form is what is left of a square matrix after eliminating its unknowns: U is
    // on and above the diagonal, and L, whose diagonal is 1, is below it. The exchanges are
    // the rows that changed places with rows 0, 1 and so on before that.
    bool isDecomposed() const { return !exchanges_.empty(); }
    const std::vector<std::size_t>& exchanges() const { return exchanges_; }
    void setDecomposed(std::vector<std::size_t> exchanges) { exchanges_ = std::move(exchanges); }

    bool operator==(const Matrix&) const = default;

private:
    std::size_t rows_ = 0;
    std::size_t columns_ = 0;
    std::vector<double> elements_;
    std::vector<std::size_t> exchanges_;
};

// Changes the size as the HP-15C does: the elements keep their order, row by row, with zeros
// after them if there are not enough.
Matrix resized(const Matrix& matrix, std::size_t rows, std::size_t columns);

Matrix identity(std::size_t size);
Matrix transposed(const Matrix& matrix);

// These need matrices whose sizes go together.
Matrix product(const Matrix& y, const Matrix& x);
Matrix residual(const Matrix& r, const Matrix& y, const Matrix& x);  // r - yx

// These all start from the LU form. A singular matrix has no inverse, so they treat it as
// one that is very near to it and has one, as the HP-15C does. Its determinant is still 0.
Matrix decomposed(const Matrix& square);  // gives back a matrix that already is in LU form
bool isSingular(const Matrix& lu);        // or so nearly that only rounding errors tell
double determinant(const Matrix& lu);
Matrix solution(const Matrix& lu, const Matrix& b);  // the x of ax = b, where lu is a

// The largest sum of the absolute values in a row.
double rowNorm(const Matrix& matrix);

// The square root of the sum of the squares of all the elements.
double frobeniusNorm(const Matrix& matrix);

// Three ways to hold a complex matrix, X + iY, as the HP-15C has them:
//   paired:       each real part has its imaginary part to the right of it
//   partitioned:  X, with Y below it
//   expanded:     X -Y, with Y X below them, which multiplies like the complex matrix
Matrix pairedToPartitioned(const Matrix& matrix);
Matrix partitionedToPaired(const Matrix& matrix);
Matrix partitionedToExpanded(const Matrix& matrix);
Matrix expandedToPartitioned(const Matrix& matrix);
