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

class CompositeCommand : public UndoCommand {
public:
    CompositeCommand(std::string name, std::vector<std::unique_ptr<UndoCommand>> commands)
        : name_(std::move(name)), commands_(std::move(commands)) {}

    void Do() override {
        for (auto& command : commands_) command->Do();
    }

    void Undo() override {
        for (auto it = commands_.rbegin(); it != commands_.rend(); ++it) (*it)->Undo();
    }

    std::string Name() const override { return name_; }

private:
    std::string name_;
    std::vector<std::unique_ptr<UndoCommand>> commands_;
};

// Undo/Redo stack with a fixed capacity.
class UndoStack {
public:
    explicit UndoStack(size_t capacity = 256) : capacity_(capacity) {}

    void Push(std::unique_ptr<UndoCommand> cmd) {
        cmd->Do();
        if (grouping_) {
            groupedCommands_.push_back(std::move(cmd));
            return;
        }
        PushExecuted(std::move(cmd));
    }

    void BeginGroup(std::string name) {
        if (grouping_) return;
        grouping_ = true;
        groupName_ = std::move(name);
        groupedCommands_.clear();
    }

    void EndGroup() {
        if (!grouping_) return;
        grouping_ = false;
        if (groupedCommands_.empty()) return;
        auto command = std::make_unique<CompositeCommand>(groupName_, std::move(groupedCommands_));
        groupName_.clear();
        PushExecuted(std::move(command));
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
        groupedCommands_.clear();
        grouping_ = false;
        groupName_.clear();
    }

    size_t Size() const { return undoStack_.size(); }

private:
    void PushExecuted(std::unique_ptr<UndoCommand> cmd) {
        while (undoStack_.size() >= capacity_) undoStack_.pop();
        undoStack_.push(std::move(cmd));
        // New command invalidates redo history
        while (!redoStack_.empty()) redoStack_.pop();
    }
    size_t capacity_;
    std::stack<std::unique_ptr<UndoCommand>> undoStack_;
    std::stack<std::unique_ptr<UndoCommand>> redoStack_;
    bool grouping_ = false;
    std::string groupName_;
    std::vector<std::unique_ptr<UndoCommand>> groupedCommands_;
};
