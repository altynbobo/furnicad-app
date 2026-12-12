#include "core/Expr.h"

#include <QtMath>
#include <algorithm>
#include <cmath>
#include <vector>

namespace fc {

namespace {

// Рекурсивный спуск:
//   or    := and ('||' and)*
//   and   := cmp ('&&' cmp)*
//   cmp   := sum (op sum)?
//   sum   := prod (('+'|'-') prod)*
//   prod  := unary (('*'|'/'|'%') unary)*
//   unary := ('-'|'+'|'!') unary | pow
//   pow   := atom ('^' unary)?
//   atom  := число | имя | имя '(' аргументы ')' | '(' or ')'
class Parser {
public:
    Parser(const QString& s, const VarLookup& vars) : m_s(s), m_vars(vars) {}

    ExprResult run()
    {
        ExprResult r;
        skip();
        if (m_pos >= m_s.size()) return fail("пустое выражение");
        r.value = parseOr();
        skip();
        if (!m_error.isEmpty()) return fail(m_error);
        if (m_pos < m_s.size()) return fail(QString("лишний символ «%1»").arg(m_s[m_pos]));
        if (!std::isfinite(r.value)) return fail("результат не число (деление на 0?)");
        return r;
    }

    QStringList names;          // собранные имена переменных
    bool collectOnly = false;   // режим сбора имён: неизвестные переменные = 0

private:
    ExprResult fail(const QString& e)
    {
        ExprResult r;
        r.ok = false;
        r.error = e;
        return r;
    }
    void error(const QString& e)
    {
        if (m_error.isEmpty()) m_error = e;
    }
    void skip()
    {
        while (m_pos < m_s.size() && m_s[m_pos].isSpace()) ++m_pos;
    }
    bool eat(const QString& tok)
    {
        skip();
        if (m_s.mid(m_pos, tok.size()) == tok) {
            m_pos += tok.size();
            return true;
        }
        return false;
    }
    QChar peek()
    {
        skip();
        return m_pos < m_s.size() ? m_s[m_pos] : QChar();
    }

    double parseOr()
    {
        double v = parseAnd();
        while (eat("||")) {
            const double b = parseAnd();
            v = (v != 0 || b != 0) ? 1 : 0;
        }
        return v;
    }
    double parseAnd()
    {
        double v = parseCmp();
        while (eat("&&")) {
            const double b = parseCmp();
            v = (v != 0 && b != 0) ? 1 : 0;
        }
        return v;
    }
    double parseCmp()
    {
        double v = parseSum();
        const double eps = 1e-9;
        if (eat("<=")) return v <= parseSum() + eps ? 1 : 0;
        if (eat(">=")) return v >= parseSum() - eps ? 1 : 0;
        if (eat("==")) return std::abs(v - parseSum()) < eps ? 1 : 0;
        if (eat("!=")) return std::abs(v - parseSum()) >= eps ? 1 : 0;
        if (eat("<")) return v < parseSum() - eps ? 1 : 0;
        if (eat(">")) return v > parseSum() + eps ? 1 : 0;
        return v;
    }
    double parseSum()
    {
        double v = parseProd();
        for (;;) {
            if (eat("+")) v += parseProd();
            else if (peek() == '-') { ++m_pos; v -= parseProd(); }
            else break;
        }
        return v;
    }
    double parseProd()
    {
        double v = parseUnary();
        for (;;) {
            if (eat("*")) v *= parseUnary();
            else if (eat("/")) {
                const double d = parseUnary();
                if (d == 0 && !collectOnly) { error("деление на 0"); return 0; }
                v = d == 0 ? 0 : v / d;
            } else if (eat("%")) {
                const double d = parseUnary();
                v = d == 0 ? 0 : std::fmod(v, d);
            } else break;
        }
        return v;
    }
    double parseUnary()
    {
        if (peek() == '-') { ++m_pos; return -parseUnary(); }
        if (peek() == '+') { ++m_pos; return parseUnary(); }
        if (peek() == '!' && m_s.mid(m_pos, 2) != "!=") { ++m_pos; return parseUnary() == 0 ? 1 : 0; }
        return parsePow();
    }
    double parsePow()
    {
        const double v = parseAtom();
        if (eat("^")) return std::pow(v, parseUnary());
        return v;
    }
    double parseAtom()
    {
        skip();
        if (m_pos >= m_s.size()) { error("выражение оборвано"); return 0; }
        const QChar c = m_s[m_pos];
        if (c == '(') {
            ++m_pos;
            const double v = parseOr();
            if (!eat(")")) error("нет закрывающей скобки");
            return v;
        }
        if (c.isDigit() || c == '.') {
            const int start = m_pos;
            // Запятая — десятичный разделитель только вне аргументов функций
            while (m_pos < m_s.size() &&
                   (m_s[m_pos].isDigit() || m_s[m_pos] == '.' || (m_s[m_pos] == ',' && m_fnDepth == 0)))
                ++m_pos;
            // экспонента 1e3
            if (m_pos < m_s.size() && (m_s[m_pos] == 'e' || m_s[m_pos] == 'E') && m_pos + 1 < m_s.size() &&
                (m_s[m_pos + 1].isDigit() || m_s[m_pos + 1] == '-' || m_s[m_pos + 1] == '+')) {
                m_pos += 2;
                while (m_pos < m_s.size() && m_s[m_pos].isDigit()) ++m_pos;
            }
            QString num = m_s.mid(start, m_pos - start);
            num.replace(',', '.');
            bool ok = false;
            const double v = num.toDouble(&ok);
            if (!ok) error(QString("неверное число «%1»").arg(num));
            return v;
        }
        if (c.isLetter() || c == '_') {
            const int start = m_pos;
            while (m_pos < m_s.size() && (m_s[m_pos].isLetterOrNumber() || m_s[m_pos] == '_')) ++m_pos;
            const QString name = m_s.mid(start, m_pos - start);
            if (peek() == '(') {
                ++m_pos;
                std::vector<double> args;
                ++m_fnDepth;
                if (!eat(")")) {
                    do args.push_back(parseOr());
                    while (eat(",") || eat(";"));
                    if (!eat(")")) error("нет закрывающей скобки у функции " + name);
                }
                --m_fnDepth;
                return call(name, args);
            }
            if (!names.contains(name)) names << name;
            if (collectOnly) return 1;
            bool ok = false;
            const double v = m_vars ? m_vars(name, &ok) : 0;
            if (!ok) error(QString("неизвестный параметр «%1»").arg(name));
            return v;
        }
        error(QString("неожиданный символ «%1»").arg(c));
        ++m_pos;
        return 0;
    }

    double call(const QString& fn, const std::vector<double>& a)
    {
        const QString f = fn.toLower();
        auto need = [&](size_t lo, size_t hi) {
            if (a.size() < lo || a.size() > hi) {
                error(QString("функция %1: неверное число аргументов").arg(fn));
                return false;
            }
            return true;
        };
        auto stepRound = [&](double (*op)(double)) {
            if (!need(1, 2)) return 0.0;
            if (a.size() == 2 && a[1] != 0) return op(a[0] / a[1]) * a[1];
            return op(a[0]);
        };
        if (f == "min" && need(1, 99)) return *std::min_element(a.begin(), a.end());
        if (f == "max" && need(1, 99)) return *std::max_element(a.begin(), a.end());
        if (f == "abs" && need(1, 1)) return std::abs(a[0]);
        if (f == "sqrt" && need(1, 1)) return std::sqrt(a[0]);
        if (f == "round") return stepRound([](double x) { return std::round(x); });
        if (f == "floor") return stepRound([](double x) { return std::floor(x); });
        if (f == "ceil") return stepRound([](double x) { return std::ceil(x); });
        if (f == "sin" && need(1, 1)) return std::sin(qDegreesToRadians(a[0]));
        if (f == "cos" && need(1, 1)) return std::cos(qDegreesToRadians(a[0]));
        if (f == "tan" && need(1, 1)) return std::tan(qDegreesToRadians(a[0]));
        if (f == "if" && need(3, 3)) return a[0] != 0 ? a[1] : a[2];
        if (f == "clamp" && need(3, 3)) return std::clamp(a[0], a[1], a[2]);
        if (m_error.isEmpty()) error(QString("неизвестная функция «%1»").arg(fn));
        return 0;
    }

    QString m_s;
    VarLookup m_vars;
    int m_pos = 0;
    int m_fnDepth = 0;
    QString m_error;
};

} // namespace

ExprResult evalExpr(const QString& expr, const VarLookup& vars)
{
    Parser p(expr, vars);
    return p.run();
}

QStringList exprVariables(const QString& expr)
{
    Parser p(expr, nullptr);
    p.collectOnly = true;
    p.run();
    return p.names;
}

bool isPlainNumber(const QString& expr, double* value)
{
    QString s = expr.trimmed();
    s.replace(',', '.');
    bool ok = false;
    const double v = s.toDouble(&ok);
    if (ok && value) *value = v;
    return ok;
}

bool isValidParamName(const QString& name)
{
    if (name.isEmpty() || !(name[0].isLetter() || name[0] == '_')) return false;
    for (const QChar c : name)
        if (!(c.isLetterOrNumber() || c == '_')) return false;
    static const QStringList reserved{"min", "max", "abs", "sqrt", "round", "floor", "ceil",
                                      "sin", "cos", "tan", "if", "clamp"};
    return !reserved.contains(name.toLower());
}

QString numToExpr(double v)
{
    if (std::abs(v - std::round(v)) < 1e-9) return QString::number(qint64(std::llround(v)));
    QString s = QString::number(v, 'f', 3);
    while (s.endsWith('0')) s.chop(1);
    if (s.endsWith('.')) s.chop(1);
    return s;
}

} // namespace fc
