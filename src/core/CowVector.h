#pragma once
// A std::vector shared between copies until one of them changes (copy on write). Track::clips is one: copying a
// timeline (each drag step, each preview snapshot, each undo state) then shares every track's events instead of
// copying thousands of them, and comparing two timelines skips the tracks that are still the same array.
//
// Reading (const access) never copies. Any non-const access (operator[], begin(), push_back...) first makes the
// array this object's own if another copy shares it. So, as with Qt's implicitly shared containers: don't keep a
// reference, pointer or iterator from non-const access across a copy of the owner and write through it afterwards
// (the write would show in the copy too). Copy first, then take what you will change.
//
// The use count check is safe with other threads: only the thread that owns this object can make a new sharer of
// its array (by copying it), so a count of 1 seen here stays 1.
//
// seal() makes the array unchangeable for good: any later write by any holder copies it first. The undo history
// seals what it records and keeps only a weak handle (handle()/fromHandle()), so while anything still holds the
// array the history can hand it back as it was, and it costs the history no memory.

#include <algorithm>
#include <atomic>
#include <initializer_list>
#include <memory>
#include <vector>

template <class T>
class CowVector {
public:
    using Vector = std::vector<T>;
    using value_type = T;
    using size_type = typename Vector::size_type;
    using difference_type = typename Vector::difference_type;
    using reference = T&;
    using const_reference = const T&;
    using iterator = typename Vector::iterator;
    using const_iterator = typename Vector::const_iterator;
    using reverse_iterator = typename Vector::reverse_iterator;
    using const_reverse_iterator = typename Vector::const_reverse_iterator;

    struct Buffer {
        Vector v;
        mutable std::atomic<bool> sealed{false};
        explicit Buffer(Vector x) : v(std::move(x)) {}
    };
    using Handle = std::weak_ptr<const Buffer>;

    CowVector() = default;
    CowVector(const Vector& v) : d(v.empty() ? nullptr : std::make_shared<Buffer>(v)) {}
    CowVector(Vector&& v) : d(v.empty() ? nullptr : std::make_shared<Buffer>(std::move(v))) {}
    CowVector(std::initializer_list<T> l) : CowVector(Vector(l)) {}
    template <class It>
    CowVector(It first, It last) : CowVector(Vector(first, last)) {}

    // Reading.
    const Vector& vec() const { return d ? d->v : empty_(); }
    operator const Vector&() const { return vec(); }
    size_type size() const { return d ? d->v.size() : 0; }
    bool empty() const { return !d || d->v.empty(); }
    const T& operator[](size_type i) const { return d->v[i]; }
    const T& at(size_type i) const { return vec().at(i); }
    const T& front() const { return d->v.front(); }
    const T& back() const { return d->v.back(); }
    const T* data() const { return vec().data(); }
    const_iterator begin() const { return vec().begin(); }
    const_iterator end() const { return vec().end(); }
    const_iterator cbegin() const { return vec().begin(); }
    const_iterator cend() const { return vec().end(); }
    const_reverse_iterator rbegin() const { return vec().rbegin(); }
    const_reverse_iterator rend() const { return vec().rend(); }
    // Whether two copies still share one array (then they are equal without looking).
    bool sharesWith(const CowVector& o) const { return d == o.d; }
    bool operator==(const CowVector& o) const { return d == o.d || vec() == o.vec(); }
    void seal() const
    {
        if (d)
            d->sealed = true;
    }
    Handle handle() const { return d; }
    bool is(const Handle& h) const
    {
        const auto s = h.lock();
        return s && s == d;
    }
    // The sealed array behind `h`, if anything still holds it.
    static bool fromHandle(const Handle& h, CowVector& out)
    {
        auto s = h.lock();
        if (!s || !s->sealed)
            return false;
        out.d = std::const_pointer_cast<Buffer>(std::move(s));
        return true;
    }

    // Changing (each makes the array this object's own first).
    Vector& mut()
    {
        if (!d)
            d = std::make_shared<Buffer>(Vector());
        else if (d.use_count() > 1 || d->sealed)
            d = std::make_shared<Buffer>(d->v);
        return d->v;
    }
    T& operator[](size_type i) { return mut()[i]; }
    T& at(size_type i) { return mut().at(i); }
    T& front() { return mut().front(); }
    T& back() { return mut().back(); }
    T* data() { return mut().data(); }
    iterator begin() { return mut().begin(); }
    iterator end() { return mut().end(); }
    reverse_iterator rbegin() { return mut().rbegin(); }
    reverse_iterator rend() { return mut().rend(); }
    void push_back(const T& v) { mut().push_back(v); }
    void push_back(T&& v) { mut().push_back(std::move(v)); }
    template <class... A>
    T& emplace_back(A&&... a) { return mut().emplace_back(std::forward<A>(a)...); }
    void pop_back() { mut().pop_back(); }
    // (Iterator arguments come from begin()/end() of this object, which already made the array its own.)
    iterator insert(const_iterator pos, const T& v) { return mut().insert(pos, v); }
    iterator insert(const_iterator pos, T&& v) { return mut().insert(pos, std::move(v)); }
    template <class It>
    iterator insert(const_iterator pos, It first, It last) { return mut().insert(pos, first, last); }
    iterator erase(const_iterator pos) { return mut().erase(pos); }
    iterator erase(const_iterator first, const_iterator last) { return mut().erase(first, last); }
    void clear() { d.reset(); }
    void reserve(size_type n) { mut().reserve(n); }
    void resize(size_type n) { mut().resize(n); }
    void assign(size_type n, const T& v) { mut().assign(n, v); }
    template <class It>
    void assign(It first, It last) { mut().assign(first, last); }
    void swap(CowVector& o) noexcept { d.swap(o.d); }

private:
    static const Vector& empty_()
    {
        static const Vector e;
        return e;
    }
    std::shared_ptr<Buffer> d;
};

template <class T, class Pred>
typename CowVector<T>::size_type erase_if(CowVector<T>& v, Pred pred)
{
    return std::erase_if(v.mut(), pred);
}
