#pragma once

#include <stack>
#include <memory>
#include <vector>
#include <functional>
#include <string>

// A command that can be undone and redone.
class UndoCommand {
public:
    virtual ~UndoCommand() = default;
    virtual void Do() = 0;
    virtual void Undo() = 0;
    virtual std::string Name() const = 0;
};

// A command that bundles a do/undo lambda pair.
template <typename DoFn, typename UndoFn>
class LambdaCommand : public UndoCommand {
public:
    LambdaCommand(DoFn doFn, UndoFn undoFn, std::string name)
        : doFn_(std::move(doFn)), undoFn_(std::move(undoFn)), name_(std::move(name)) {}

    void Do() override { doFn_(); }
    void Undo() override { undoFn_(); }
    std::string Name() const override { return name_; }

private:
    DoFn doFn_;
    UndoFn undoFn_;
    std::string name_;
};

// Undo/Redo stack with a fixed capacity.
class UndoStack {
public:
    explicit UndoStack(size_t capacity = 256) : capacity_(capacity) {}

    void Push(std::unique_ptr<UndoCommand> cmd) {
        cmd->Do();
        while (undoStack_.size() >= capacity_) undoStack_.pop();
        undoStack_.push(std::move(cmd));
        // New command invalidates redo history
        while (!redoStack_.empty()) redoStack_.pop();
    }

    bool Undo() {
        if (undoStack_.empty()) return false;
        auto cmd = std::move(undoStack_.top());
        undoStack_.pop();
        cmd->Undo();
        redoStack_.push(std::move(cmd));
        return true;
    }

    bool Redo() {
        if (redoStack_.empty()) return false;
        auto cmd = std::move(redoStack_.top());
        redoStack_.pop();
        cmd->Do();
        undoStack_.push(std::move(cmd));
        return true;
    }

    bool CanUndo() const { return !undoStack_.empty(); }
    bool CanRedo() const { return !redoStack_.empty(); }
    std::string UndoName() const { return undoStack_.empty() ? std::string() : undoStack_.top()->Name(); }
    std::string RedoName() const { return redoStack_.empty() ? std::string() : redoStack_.top()->Name(); }

    void Clear() {
        while (!undoStack_.empty()) undoStack_.pop();
        while (!redoStack_.empty()) redoStack_.pop();
    }

    size_t Size() const { return undoStack_.size(); }

private:
    size_t capacity_;
    std::stack<std::unique_ptr<UndoCommand>> undoStack_;
    std::stack<std::unique_ptr<UndoCommand>> redoStack_;
};
